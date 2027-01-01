/* ps3dev newlib may allocate before its metalock constructor runs.
 * Serialize lazy initialization without malloc or constructor ordering.
 * Keep real recursive LV2 mutexes: locking is never disabled.
 */
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/process.h>
#include <sys/systime.h>

static volatile unsigned int init_gate;
void __libc_auto_lock_allocate(__libc_lock_t *lock)
{
    /* Blocking briefly lets a lower-priority initializer finish. */
    while (__sync_lock_test_and_set(&init_gate, 1)) sysUsleep(50);
    if (!lock->attribute) {
        const sys_lwmutex_attr_t attr = {
            SYS_LWMUTEX_PROTOCOL_PRIO, SYS_LWMUTEX_ATTR_RECURSIVE,
            {'a','f','l','i','b','c',0,0}
        };
        if (sysLwMutexCreate((sys_lwmutex_t *)lock, &attr))
            sysProcessExit(90);
    }
    __sync_lock_release(&init_gate);
}
