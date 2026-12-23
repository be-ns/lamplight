"""Changes the card of a simulated reader between two runs: card.img in the output folder, a FAT32 volume."""

import contextlib
import struct

SECTOR = 512
END = 0x0FFFFFF8


class CardImage:
    def __init__(self, file):
        self.file = file
        start = struct.unpack("<I", self.read(0x1BE + 8, 4))[0] * SECTOR
        boot = self.read(start, SECTOR)
        assert boot[82:87] == b"FAT32", "no FAT32 volume"
        self.per_cluster = boot[13] * SECTOR
        reserved, self.copies = struct.unpack("<HB", boot[14:17])
        self.fat_size = struct.unpack("<I", boot[36:40])[0] * SECTOR
        self.root = struct.unpack("<I", boot[44:48])[0]
        self.info = start + struct.unpack("<H", boot[48:50])[0] * SECTOR
        self.fat = start + reserved * SECTOR
        self.data = self.fat + self.copies * self.fat_size
        sectors = struct.unpack("<I", boot[32:36])[0]
        self.clusters = (sectors * SECTOR - (self.data - start)) // self.per_cluster

    def read(self, at, size):
        self.file.seek(at)
        return self.file.read(size)

    def write(self, at, data):
        self.file.seek(at)
        self.file.write(data)

    def at(self, cluster):
        return self.data + (cluster - 2) * self.per_cluster

    def chain(self, cluster):
        while 2 <= cluster < END:
            yield cluster
            cluster = struct.unpack("<I", self.read(self.fat + 4 * cluster, 4))[0] & 0x0FFFFFFF

    def entries(self, folder):
        """Name, where its entries are, and the short entry of each thing in a folder."""
        long, places = {}, []
        for cluster in self.chain(folder):
            block = self.read(self.at(cluster), self.per_cluster)
            for i in range(0, len(block), 32):
                entry = block[i : i + 32]
                if entry[0] == 0:
                    return
                if entry[0] == 0xE5:
                    long, places = {}, []
                    continue
                places.append(self.at(cluster) + i)
                if entry[11] == 0x0F:
                    long[entry[0] & 0x1F] = entry[1:11] + entry[14:26] + entry[28:32]
                    continue
                if long:
                    name = b"".join(long[k] for k in sorted(long)).decode("utf-16-le").split("\0")[0]
                else:
                    name = entry[:8].decode("latin-1").rstrip() + "." + entry[8:11].decode("latin-1").rstrip()
                    name = name.rstrip(".")
                yield name, places, entry
                long, places = {}, []

    def find(self, path):
        cluster = self.root
        parts = path.strip("/").split("/")
        for i, part in enumerate(parts):
            for name, places, entry in self.entries(cluster):
                if name.lower() == part.lower():
                    break
            else:
                raise FileNotFoundError(path)
            high, low, size = struct.unpack("<H4xHI", entry[20:32])
            cluster = high << 16 | low
        return places, cluster, size

    def remove(self, path):
        places, first, _ = self.find(path)
        for place in places:
            self.write(place, b"\xe5")
        for cluster in list(self.chain(first)):
            self.set(cluster, 0)

    def set(self, cluster, value):
        for copy in range(self.copies):
            self.write(self.fat + copy * self.fat_size + 4 * cluster, struct.pack("<I", value))

    def content(self, path):
        _, first, size = self.find(path)
        return b"".join(self.read(self.at(cluster), self.per_cluster) for cluster in self.chain(first))[:size]

    def replace(self, path, data):
        """Other bytes in a file, no more than it has room for."""
        places, first, _ = self.find(path)
        chain = list(self.chain(first))
        assert len(data) <= len(chain) * self.per_cluster
        for i, cluster in enumerate(chain):
            self.write(self.at(cluster), data[i * self.per_cluster : (i + 1) * self.per_cluster])
        self.write(places[-1] + 28, struct.pack("<I", len(data)))

    def fill(self):
        """No free cluster is left. Gives back what `restore` needs."""
        before = self.read(self.fat, self.fat_size), self.read(self.info, SECTOR)
        table = bytearray(before[0])
        for at in range(8, 4 * (self.clusters + 2), 4):
            if table[at : at + 4] == b"\0\0\0\0":
                table[at : at + 4] = b"\xff\xff\xff\x0f"
        for copy in range(self.copies):
            self.write(self.fat + copy * self.fat_size, bytes(table))
        self.write(self.info + 488, struct.pack("<II", 0, 2))
        return bytes(table), before

    def make_room(self, filled):
        """Frees what `fill` took, and keeps what the firmware changed since."""
        table, (old, info) = filled
        now = bytearray(self.read(self.fat, self.fat_size))
        for at in range(8, 4 * (self.clusters + 2), 4):
            if old[at : at + 4] == b"\0\0\0\0" and now[at : at + 4] == table[at : at + 4]:
                now[at : at + 4] = b"\0\0\0\0"
        for copy in range(self.copies):
            self.write(self.fat + copy * self.fat_size, bytes(now))
        self.write(self.info, info)


@contextlib.contextmanager
def card_image(out):
    with open(out / "card.img", "r+b") as file:
        yield CardImage(file)


@contextlib.contextmanager
def card_taken_out(out):
    """Without its first sectors a card can't be mounted, as if none were in the reader."""
    with open(out / "card.img", "r+b") as file:
        first = file.read(64 * SECTOR)
        file.seek(0)
        file.write(b"\0" * len(first))
    yield
    with open(out / "card.img", "r+b") as file:
        file.write(first)
