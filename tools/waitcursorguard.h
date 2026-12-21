#ifndef WAITCURSORGUARD_H
#define WAITCURSORGUARD_H

/**
 * @brief RAII-luokka odotuskursorin (QApplication::setOverrideCursor) hallintaan.
 *
 * Varmistaa, että kursori palautuu normaaliksi myös silloin kun funktiosta
 * poistutaan kesken (esim. early return virhetilanteessa).
 */
class WaitCursorGuard
{
public:
    explicit WaitCursorGuard(bool enabled = true);
    ~WaitCursorGuard();

    WaitCursorGuard(const WaitCursorGuard&) = delete;
    WaitCursorGuard& operator=(const WaitCursorGuard&) = delete;

    void release();

private:
    bool active_ = false;
};

#endif // WAITCURSORGUARD_H
