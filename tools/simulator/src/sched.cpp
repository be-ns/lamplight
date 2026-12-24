// Virtual time and FreeRTOS. Every task is a coroutine on one host thread; a
// switch happens only where a task blocks, and time moves only when all tasks
// are blocked (plus a microsecond per clock read, so polling loops end).
#include <Arduino.h>
#include <pthread.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdlib>
#include <deque>
#include <map>
#include <unordered_map>

#include "sim.h"

#if defined(__SANITIZE_ADDRESS__)
#include <sanitizer/common_interface_defs.h>
#define SIM_ASAN 1
#else
#define SIM_ASAN 0
#endif

struct SimTask {
  ucontext_t context;
  char* stack = nullptr;
  size_t stackSize = 0;
  void* fakeStack = nullptr;
  void (*fn)(void*) = nullptr;
  void* arg = nullptr;
  std::string name;
  unsigned prio = 1;
  uint32_t declaredStack = 0;
  enum { Ready, Blocked, Suspended, Dead } state = Ready;
  uint64_t readySeq = 0;
  uint64_t wakeAt = sim::NEVER;
  bool timedOut = false;
  uint64_t spunUs = 0;
  uint32_t notifyValue = 0;
  bool notifyPending = false;
  bool waitingNotify = false;
  bool firmware = true;
};

struct SimQueue {
  enum Kind { Queue, Mutex, RecursiveMutex, Semaphore } kind = Queue;
  size_t length = 1, itemSize = 0;
  std::deque<std::vector<uint8_t>> items;
  size_t count = 0;  // semaphores and mutexes
  SimTask* holder = nullptr;
  int holds = 0;
  std::deque<SimTask*> readers, writers;
};

namespace sim {
namespace {

constexpr size_t HOST_STACK = SIM_ASAN ? 8u << 20 : 2u << 20;
constexpr uint64_t SPIN_SLICE_US = 2000;

std::vector<SimTask*> tasks;
SimTask* current = nullptr;
SimTask* reapable = nullptr;
uint64_t readyCounter = 0;
int criticalDepth = 0;
bool inInterrupt = false;
std::multimap<uint64_t, std::function<void()>> hardwareEvents;
ucontext_t rootContext;

void makeReady(SimTask* t, bool timedOut) {
  t->state = SimTask::Ready;
  t->timedOut = timedOut;
  t->wakeAt = NEVER;
  t->readySeq = ++readyCounter;
}

void runDue() {
  while (!hardwareEvents.empty() && hardwareEvents.begin()->first <= machine->nowUs) {
    auto fn = std::move(hardwareEvents.begin()->second);
    hardwareEvents.erase(hardwareEvents.begin());
    const bool nested = inInterrupt;
    inInterrupt = true;
    fn();
    inInterrupt = nested;
  }
  for (SimTask* t : tasks) {
    if (t->state == SimTask::Blocked && t->wakeAt <= machine->nowUs) makeReady(t, true);
  }
}

void switchTo(SimTask* next) {
  SimTask* prev = current;
  if (next == prev) return;
  current = next;
#if SIM_ASAN
  __sanitizer_start_switch_fiber(prev && prev->state != SimTask::Dead ? &prev->fakeStack : nullptr, next->stack,
                                 next->stackSize);
#endif
  if (prev) {
    swapcontext(&prev->context, &next->context);
  } else {
    swapcontext(&rootContext, &next->context);
  }
#if SIM_ASAN
  __sanitizer_finish_switch_fiber(current->fakeStack, nullptr, nullptr);
#endif
  if (reapable && reapable != current) {
    munmap(reapable->stack, reapable->stackSize);
    delete reapable;
    reapable = nullptr;
  }
}

void schedule() {
  for (;;) {
    runDue();
    SimTask* best = nullptr;
    for (SimTask* t : tasks) {
      if (t->state != SimTask::Ready) continue;
      if (!best || t->prio > best->prio || (t->prio == best->prio && t->readySeq < best->readySeq)) best = t;
    }
    if (best) {
      best->spunUs = 0;
      switchTo(best);
      return;
    }
    uint64_t next = hardwareEvents.empty() ? NEVER : hardwareEvents.begin()->first;
    for (SimTask* t : tasks) {
      if (t->state == SimTask::Blocked) next = std::min(next, t->wakeAt);
    }
    if (next == NEVER) {
      event("deadlock", "\"note\":\"every task waits forever\"");
      endBoot(Exit::Hung);
    }
    machine->nowUs = std::max(machine->nowUs, next);
  }
}

// Blocks the current task until woken or until the given time. False: timed out.
bool block(uint64_t until) {
  assert(!inInterrupt && criticalDepth == 0);
  current->state = SimTask::Blocked;
  current->wakeAt = until;
  schedule();
  return !current->timedOut;
}

void trampoline() {
#if SIM_ASAN
  __sanitizer_finish_switch_fiber(nullptr, nullptr, nullptr);
#endif
  current->fn(current->arg);
  vTaskDelete(nullptr);
}

uint64_t deadline(TickType_t ticks) {
  return ticks == portMAX_DELAY ? NEVER : machine->nowUs + static_cast<uint64_t>(ticks) * 1000;
}

bool wakeOne(std::deque<SimTask*>& waiters) {
  if (waiters.empty()) return false;
  auto best = waiters.begin();
  for (auto it = waiters.begin(); it != waiters.end(); ++it) {
    if ((*it)->prio > (*best)->prio) best = it;
  }
  SimTask* t = *best;
  waiters.erase(best);
  makeReady(t, false);
  return true;
}

// Waits on a queue's reader or writer list. False when the time ran out.
bool waitOn(std::deque<SimTask*>& waiters, uint64_t until) {
  if (machine->nowUs >= until) return false;
  waiters.push_back(current);
  SimTask* self = current;
  if (block(until)) return true;
  std::erase(waiters, self);
  return false;
}

SimTask* newTask(void (*fn)(void*), void* arg, const char* name, unsigned prio) {
  auto* t = new SimTask;
  t->fn = fn;
  t->arg = arg;
  t->name = name ? name : "";
  t->prio = prio;
  t->stackSize = HOST_STACK;
  t->stack = static_cast<char*>(
      mmap(nullptr, HOST_STACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
  if (t->stack == MAP_FAILED) {
    delete t;
    return nullptr;
  }
  mprotect(t->stack, 4096, PROT_NONE);
  getcontext(&t->context);
  t->context.uc_stack.ss_sp = t->stack;
  t->context.uc_stack.ss_size = t->stackSize;
  t->context.uc_link = nullptr;
  makecontext(&t->context, trampoline, 0);
  t->readySeq = ++readyCounter;
  tasks.push_back(t);
  return t;
}

}  // namespace

uint64_t nowUs() { return machine->nowUs; }

void tick(uint32_t us) {
  machine->nowUs += us;
  if (!current || inInterrupt || criticalDepth) return;
  current->spunUs += us;
  if (current->spunUs >= SPIN_SLICE_US) {
    // The second core would have been running all this time.
    current->state = SimTask::Ready;
    current->readySeq = ++readyCounter;
    schedule();
  } else if (!hardwareEvents.empty() && hardwareEvents.begin()->first <= machine->nowUs) {
    runDue();
  }
}

void sleepUntilUs(uint64_t t) {
  if (t > machine->nowUs) block(t);
}
void sleepUs(uint64_t us) { sleepUntilUs(machine->nowUs + us); }

void at(uint64_t us, std::function<void()> fn) { hardwareEvents.emplace(us, std::move(fn)); }

SimTask* spawn(void (*fn)(void*), void* arg, const char* name, unsigned prio) {
  SimTask* t = newTask(fn, arg, name, prio);
  t->firmware = false;
  return t;
}

void runScheduler() { schedule(); }

bool inTask() { return current && !inInterrupt; }

}  // namespace sim

using namespace sim;

unsigned long millis() {
  tick(1);
  return static_cast<unsigned long>((machine->nowUs - machine->bootUs) / 1000);
}
unsigned long micros() {
  tick(1);
  return static_cast<unsigned long>(machine->nowUs - machine->bootUs);
}
int64_t esp_timer_get_time() {
  tick(1);
  return static_cast<int64_t>(machine->nowUs - machine->bootUs);
}
void delay(uint32_t ms) { vTaskDelay(ms); }
void delayMicroseconds(uint32_t us) { tick(us); }
void yield() { vTaskDelay(0); }

void simEnterCritical() { ++criticalDepth; }
void simExitCritical() { --criticalDepth; }

void vTaskDelay(TickType_t ticks) {
  if (ticks == 0) {
    machine->nowUs += 10;
    current->state = SimTask::Ready;
    current->readySeq = ++readyCounter;
    schedule();
    return;
  }
  sleepUs(static_cast<uint64_t>(ticks) * 1000);
}
void vTaskDelayUntil(TickType_t* last, TickType_t ticks) {
  *last += ticks;
  const TickType_t now = xTaskGetTickCount();
  if (static_cast<int32_t>(*last - now) > 0) vTaskDelay(*last - now);
}
TickType_t xTaskGetTickCount() { return static_cast<TickType_t>((machine->nowUs - machine->bootUs) / 1000); }
int xPortGetCoreID() { return 1; }
bool xPortInIsrContext() { return inInterrupt; }
size_t xPortGetFreeHeapSize() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL); }
void* pvPortMalloc(size_t n) { return malloc(n); }
void vPortFree(void* p) { free(p); }

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio,
                                   TaskHandle_t* out, BaseType_t) {
  SimTask* t = newTask(fn, arg, name, prio);
  if (!t) return pdFAIL;
  t->declaredStack = stack;
  if (out) *out = t;
  return pdPASS;
}
BaseType_t xTaskCreate(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio,
                       TaskHandle_t* out) {
  return xTaskCreatePinnedToCore(fn, name, stack, arg, prio, out, 0);
}
TaskHandle_t xTaskCreateStatic(TaskFunction_t fn, const char* name, uint32_t stack, void* arg, UBaseType_t prio,
                               StackType_t*, StaticTask_t*) {
  TaskHandle_t t = nullptr;
  xTaskCreatePinnedToCore(fn, name, stack, arg, prio, &t, 0);
  return t;
}
TaskHandle_t xTaskCreateStaticPinnedToCore(TaskFunction_t fn, const char* name, uint32_t stack, void* arg,
                                           UBaseType_t prio, StackType_t* memory, StaticTask_t* task, BaseType_t) {
  return xTaskCreateStatic(fn, name, stack, arg, prio, memory, task);
}
void vTaskDelete(TaskHandle_t task) {
  SimTask* t = task ? task : current;
  std::erase(tasks, t);
  if (t != current) {
    munmap(t->stack, t->stackSize);
    delete t;
    return;
  }
  t->state = SimTask::Dead;
  reapable = t;
  schedule();
  abort();  // not reached
}
TaskHandle_t xTaskGetCurrentTaskHandle() { return current; }
const char* pcTaskGetName(TaskHandle_t t) { return (t ? t : current)->name.c_str(); }
UBaseType_t uxTaskPriorityGet(TaskHandle_t t) { return (t ? t : current)->prio; }
void vTaskPrioritySet(TaskHandle_t t, UBaseType_t prio) { (t ? t : current)->prio = prio; }
// Host frames say nothing about Xtensa stacks: report half of what was asked for.
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t t) { return (t ? t : current)->declaredStack / 2; }
eTaskState eTaskGetState(TaskHandle_t t) {
  if (t == current) return eRunning;
  switch (t->state) {
    case SimTask::Ready:
      return eReady;
    case SimTask::Blocked:
      return eBlocked;
    case SimTask::Suspended:
      return eSuspended;
    default:
      return eDeleted;
  }
}
void vTaskSuspend(TaskHandle_t task) {
  SimTask* t = task ? task : current;
  t->state = SimTask::Suspended;
  if (t == current) schedule();
}
void vTaskResume(TaskHandle_t t) {
  if (t->state == SimTask::Suspended) makeReady(t, false);
}

BaseType_t xTaskNotify(TaskHandle_t t, uint32_t value, eNotifyAction action) {
  switch (action) {
    case eSetBits:
      t->notifyValue |= value;
      break;
    case eIncrement:
      ++t->notifyValue;
      break;
    case eSetValueWithoutOverwrite:
      if (t->notifyPending) return pdFAIL;
      [[fallthrough]];
    case eSetValueWithOverwrite:
      t->notifyValue = value;
      break;
    case eNoAction:
      break;
  }
  t->notifyPending = true;
  if (t->waitingNotify && t->state == SimTask::Blocked) makeReady(t, false);
  return pdPASS;
}
BaseType_t xTaskNotifyGive(TaskHandle_t t) { return xTaskNotify(t, 0, eIncrement); }
void vTaskNotifyGiveFromISR(TaskHandle_t t, BaseType_t* woken) {
  xTaskNotifyGive(t);
  if (woken) *woken = pdTRUE;
}
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks) {
  SimTask* self = current;
  if (self->notifyValue == 0 && ticks) {
    self->waitingNotify = true;
    block(deadline(ticks));
    self->waitingNotify = false;
  }
  const uint32_t value = self->notifyValue;
  if (value) self->notifyValue = clear ? 0 : value - 1;
  self->notifyPending = false;
  return value;
}
BaseType_t xTaskNotifyWait(uint32_t clearIn, uint32_t clearOut, uint32_t* value, TickType_t ticks) {
  SimTask* self = current;
  if (!self->notifyPending) {
    self->notifyValue &= ~clearIn;
    if (ticks) {
      self->waitingNotify = true;
      block(deadline(ticks));
      self->waitingNotify = false;
    }
  }
  if (value) *value = self->notifyValue;
  if (!self->notifyPending) return pdFALSE;
  self->notifyValue &= ~clearOut;
  self->notifyPending = false;
  return pdTRUE;
}

// --- Queues and semaphores ---------------------------------------------------

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize) {
  auto* q = new SimQueue;
  q->length = length;
  q->itemSize = itemSize;
  return q;
}
QueueHandle_t xQueueCreateStatic(UBaseType_t length, UBaseType_t itemSize, uint8_t*, StaticQueue_t*) {
  return xQueueCreate(length, itemSize);
}
void vQueueDelete(QueueHandle_t q) { delete q; }
BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t ticks) {
  const uint64_t until = deadline(ticks);
  while (q->items.size() >= q->length) {
    if (inInterrupt || !waitOn(q->writers, until)) return errQUEUE_FULL;
  }
  const auto* p = static_cast<const uint8_t*>(item);
  q->items.emplace_back(p, p + q->itemSize);
  wakeOne(q->readers);
  return pdPASS;
}
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void* item, BaseType_t* woken) {
  if (woken) *woken = pdFALSE;
  return xQueueSend(q, item, 0);
}
BaseType_t xQueueOverwrite(QueueHandle_t q, const void* item) {
  q->items.clear();
  return xQueueSend(q, item, 0);
}
BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t ticks) {
  if (!xQueuePeek(q, item, ticks)) return pdFALSE;
  q->items.pop_front();
  wakeOne(q->writers);
  return pdTRUE;
}
BaseType_t xQueuePeek(QueueHandle_t q, void* item, TickType_t ticks) {
  const uint64_t until = deadline(ticks);
  if (q->kind != SimQueue::Queue) {  // peeking at a semaphore: is it free?
    while (q->count == 0) {
      if (!waitOn(q->readers, until)) return pdFALSE;
      if (q->count) wakeOne(q->readers);
    }
    return pdTRUE;
  }
  while (q->items.empty()) {
    if (!waitOn(q->readers, until)) return pdFALSE;
  }
  if (item && q->itemSize) memcpy(item, q->items.front().data(), q->itemSize);
  return pdTRUE;
}
BaseType_t xQueueReset(QueueHandle_t q) {
  q->items.clear();
  while (wakeOne(q->writers)) {
  }
  return pdPASS;
}
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) { return q->kind == SimQueue::Queue ? q->items.size() : q->count; }

static SemaphoreHandle_t newSemaphore(SimQueue::Kind kind, size_t max, size_t initial) {
  auto* q = new SimQueue;
  q->kind = kind;
  q->length = max;
  q->count = initial;
  return q;
}
SemaphoreHandle_t xSemaphoreCreateMutex() { return newSemaphore(SimQueue::Mutex, 1, 1); }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return newSemaphore(SimQueue::RecursiveMutex, 1, 1); }
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t*) { return xSemaphoreCreateMutex(); }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutexStatic(StaticSemaphore_t*) { return xSemaphoreCreateRecursiveMutex(); }
SemaphoreHandle_t xSemaphoreCreateBinary() { return newSemaphore(SimQueue::Semaphore, 1, 0); }
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t*) { return xSemaphoreCreateBinary(); }
SemaphoreHandle_t xSemaphoreCreateCounting(UBaseType_t max, UBaseType_t initial) {
  return newSemaphore(SimQueue::Semaphore, max, initial);
}
void vSemaphoreDelete(SemaphoreHandle_t s) { delete s; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks) {
  const uint64_t until = deadline(ticks);
  if (s->kind == SimQueue::Mutex && s->holder == current && ticks == portMAX_DELAY) {
    event("firmware_deadlock", "\"note\":\"task %s takes a mutex it already holds\"", current->name.c_str());
    endBoot(Exit::Hung);
  }
  while (s->count == 0) {
    if (!waitOn(s->readers, until)) return pdFALSE;
  }
  --s->count;
  if (s->kind != SimQueue::Semaphore) s->holder = current;
  return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) {
  if (s->kind == SimQueue::Mutex && s->holder != current) return pdFAIL;
  if (s->count >= s->length) return pdFAIL;
  ++s->count;
  s->holder = nullptr;
  wakeOne(s->readers);
  return pdPASS;
}
BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t s, BaseType_t* woken) {
  if (woken) *woken = pdFALSE;
  return xSemaphoreGive(s);
}
BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t s, TickType_t ticks) {
  if (s->holder != current && !xSemaphoreTake(s, ticks)) return pdFALSE;
  ++s->holds;
  return pdTRUE;
}
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t s) {
  if (s->holder != current) return pdFAIL;
  if (--s->holds > 0) return pdPASS;
  return xSemaphoreGive(s);
}
TaskHandle_t xSemaphoreGetMutexHolder(SemaphoreHandle_t s) { return s->holder; }

// --- std::mutex ----------------------------------------------------------------
// All tasks share one host thread, so the C library cannot tell them apart.
// The linker sends the firmware's pthread mutex calls here (--wrap).

struct HostMutex {
  SimTask* holder = nullptr;
  int holds = 0;
};
static std::unordered_map<pthread_mutex_t*, HostMutex>& hostMutexes() {
  static std::unordered_map<pthread_mutex_t*, HostMutex> map;
  return map;
}
extern "C" {
int __wrap_pthread_mutex_trylock(pthread_mutex_t* m) {
  HostMutex& h = hostMutexes()[m];
  if (h.holds && (h.holder != current || (m->__data.__kind & 3) != PTHREAD_MUTEX_RECURSIVE_NP)) return EBUSY;
  h.holder = current;
  ++h.holds;
  return 0;
}
int __wrap_pthread_mutex_lock(pthread_mutex_t* m) {
  while (__wrap_pthread_mutex_trylock(m) != 0) {
    if (hostMutexes()[m].holder == current) {
      event("firmware_deadlock", "\"note\":\"task %s locks a std::mutex it already holds\"", current->name.c_str());
      endBoot(Exit::Hung);
    }
    sleepUs(100);
  }
  return 0;
}
int __wrap_pthread_mutex_unlock(pthread_mutex_t* m) {
  HostMutex& h = hostMutexes()[m];
  if (--h.holds == 0) hostMutexes().erase(m);
  return 0;
}
}

// --- esp_timer -------------------------------------------------------------------

struct esp_timer {
  esp_timer_create_args_t args;
  uint64_t due = NEVER;
  uint64_t period = 0;
  uint32_t generation = 0;
};
static std::deque<esp_timer*> dueTimers;
static SimTask* timerTask = nullptr;

static void timerTaskMain(void*) {
  for (;;) {
    while (!dueTimers.empty()) {
      esp_timer* t = dueTimers.front();
      dueTimers.pop_front();
      if (t) t->args.callback(t->args.arg);
    }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}
static void armTimer(esp_timer* t) {
  const uint32_t generation = ++t->generation;
  at(t->due, [t, generation] {
    if (t->generation != generation) return;
    dueTimers.push_back(t);
    xTaskNotifyGive(timerTask);
    if (t->period) {
      t->due += t->period;
      armTimer(t);
    } else {
      t->due = NEVER;
    }
  });
}
esp_err_t esp_timer_create(const esp_timer_create_args_t* args, esp_timer_handle_t* out) {
  if (!timerTask) timerTask = spawn(timerTaskMain, nullptr, "esp_timer", 22);
  *out = new esp_timer{*args};
  return ESP_OK;
}
static esp_err_t startTimer(esp_timer_handle_t t, uint64_t us, uint64_t period) {
  if (t->due != NEVER) return ESP_ERR_INVALID_STATE;
  t->due = machine->nowUs + us;
  t->period = period;
  armTimer(t);
  return ESP_OK;
}
esp_err_t esp_timer_start_once(esp_timer_handle_t t, uint64_t us) { return startTimer(t, us, 0); }
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { return startTimer(t, us, us); }
esp_err_t esp_timer_stop(esp_timer_handle_t t) {
  if (t->due == NEVER) return ESP_ERR_INVALID_STATE;
  t->due = NEVER;
  t->period = 0;
  ++t->generation;
  std::erase(dueTimers, t);
  return ESP_OK;
}
esp_err_t esp_timer_delete(esp_timer_handle_t t) {
  // Its armed event may still be queued, so the memory stays.
  esp_timer_stop(t);
  return ESP_OK;
}
bool esp_timer_is_active(esp_timer_handle_t t) { return t->due != NEVER; }
