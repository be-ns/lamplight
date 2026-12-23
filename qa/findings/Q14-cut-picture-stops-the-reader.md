# Q14: A picture that ends too early stops the reader for good

Screen: Reader page  
Level: Blocker  
State: fixed

## Steps

1. Make an EPUB with a PNG that ends in the middle of its data. The zip itself is whole.
2. Turn to the page with the picture.

## What happens

The page never appears, and no key or touch does anything. The drawing task runs in a loop without end. What the device does then (a watchdog may restart it) was not tested.

## What the spec says

T7: Home opens each time. A crash or a frozen screen is a Blocker.

## Evidence

The loop, from the simulator: `PNG::decode` (png.inl, case IDAT) < `PngToFramebufferConverter::decodeToFramebuffer` < `ImageBlock::render`. The text of the pages around it is fine, and so are empty, noisy and half JPEG files (`test_damaged_pictures`).

Test: `test_t07_damage.Books.test_a_cut_png` in `test/lampsim`.

## Where to look

The library reads on at the end of the file: its read function gives 0 bytes, and the loop `while (iLen)` never gets smaller. CrossPoint has the same code. The read function of `PngToFramebufferConverter` can stop it: at the end of the file it can fill the rest with zeros, which the decoder then refuses. The magazine's own pictures are checked when they are made, so this needs a damaged book from elsewhere.
