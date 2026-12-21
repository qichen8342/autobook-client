#include "waitcursorguard.h"
#include "db/kirjanpito.h"

WaitCursorGuard::WaitCursorGuard(bool enabled)
{
    if( enabled ) {
        active_ = true;
        kp()->odotusKursori(true);
    }
}

WaitCursorGuard::~WaitCursorGuard()
{
    release();
}

void WaitCursorGuard::release()
{
    if( active_ ) {
        kp()->odotusKursori(false);
        active_ = false;
    }
}
