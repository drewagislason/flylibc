/**************************************************************************************************
  FlySignal.c - Signal handling made easy
  Copyright 2024 Drew Gislason  
  license: <https://mit-license.org>
*///***********************************************************************************************
#include <string.h>
#include <signal.h>
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <execinfo.h>
#include "FlySignal.h"

/*!
  @defgroup FlySignal - Signal handling made easy

  Allows you to trap or ignore various signals, rather than your program abruptly aborting.

  Two layers, which can be used together:

  1. FlySigSetExit(): on a fatal signal, print the reason and a stack trace, then call an optional
     user exit function, which returns the exit code.

  2. FlySigAddRestore(): register an async-signal-safe "restore" function (e.g. put the terminal
     back into cooked mode) that is called on EVERY way out of the program: normal exit (atexit),
     fatal signals (SIGABRT, SIGBUS, SIGFPE, SIGHUP, SIGILL, SIGINT, SIGQUIT, SIGSEGV, SIGTERM) and
     suspend (SIGTSTP, ctrl-z). An optional "resume" function is called on SIGCONT (fg) after a
     suspend. FlyKey uses this so raw mode can stay on, yet the terminal is never left raw.

  Restore functions always run first, before any printing, so crash messages appear on a sane
  terminal. If FlySigSetExit() was not called, after restore the signal is re-raised with its
  default action, so the exit status (and core dump) is exactly as if not caught.
*/

typedef struct
{
  pfnFlySigRestore_t  pfnRestore;
  pfnFlySigResume_t   pfnResume;
} flySigRestore_t;

static pfnFlySigOnExit_t      m_pfnSigOnExit;
static const char            *m_szProgName = NULL;
static volatile sig_atomic_t  m_fReport;          // FlySigSetExit() called: print + user exit fn
static volatile sig_atomic_t  m_fInstalled;       // handlers installed
static volatile sig_atomic_t  m_fAtExit;          // atexit() registered
static volatile sig_atomic_t  m_fSuspended;       // restore done for SIGTSTP, resume pending
static volatile sig_atomic_t  m_fInHandler;       // guard against recursive fatal signals
static flySigRestore_t        m_aRestore[FLYSIG_MAX_RESTORE];
static volatile sig_atomic_t  m_nRestore;

// signals that terminate the program (in addition SIGTSTP/SIGCONT are handled for suspend)
static const int m_aFatalSigs[] =
{
  SIGABRT, SIGBUS, SIGFPE, SIGHUP, SIGILL, SIGINT, SIGQUIT, SIGSEGV, SIGTERM
};

// previous handlers, so a handler the program had installed before us is chained, not lost
#define FLYSIG_MAX_SIGS 64
static struct sigaction m_aOldAction[FLYSIG_MAX_SIGS];
static bool_t           m_afHaveOld[FLYSIG_MAX_SIGS];

static void FlySignalHandler(int sig);

/*-------------------------------------------------------------------------------------------------
  Async-signal-safe write of a string to stdout.
-------------------------------------------------------------------------------------------------*/
static void FlySigPuts(const char *sz)
{
  size_t  len = strlen(sz);
  ssize_t n;

  while(len)
  {
    n = write(STDOUT_FILENO, sz, len);
    if(n < 0 && errno == EINTR)
      continue;
    if(n <= 0)
      break;
    sz  += n;
    len -= (size_t)n;
  }
}

/*!------------------------------------------------------------------------------------------------
  Display stack trace to stdout. Uses backtrace_symbols_fd(), which does not call malloc(), so it
  is also usable from the signal handler.

  @return   none
*///-----------------------------------------------------------------------------------------------
void FlySigStackTrace(void)
{
  void   *callstack[FLYSIG_MAX_STACK_FRAMES];
  int     frames;

  fflush(stdout);
  frames = backtrace(callstack, FLYSIG_MAX_STACK_FRAMES);
  backtrace_symbols_fd(callstack, frames, STDOUT_FILENO);
}

/*!------------------------------------------------------------------------------------------------
  Call every registered restore function (most recently registered first). Async-signal-safe if
  the registered functions are. Safe to call more than once.

  @param    sig   0 for normal exit, else signal number
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlySigRestoreAll(int sig)
{
  int   i;

  for(i = (int)m_nRestore - 1; i >= 0; --i)
  {
    if(m_aRestore[i].pfnRestore)
      (*m_aRestore[i].pfnRestore)(sig);
  }
}

/*-------------------------------------------------------------------------------------------------
  Call every registered resume function (in registration order).
-------------------------------------------------------------------------------------------------*/
static void FlySigResumeAll(int sig)
{
  int   i;

  for(i = 0; i < (int)m_nRestore; ++i)
  {
    if(m_aRestore[i].pfnResume)
      (*m_aRestore[i].pfnResume)(sig);
  }
}

/*-------------------------------------------------------------------------------------------------
  atexit() handler: normal exit, including exit() from anywhere and return from main()
-------------------------------------------------------------------------------------------------*/
static void FlySigAtExit(void)
{
  FlySigRestoreAll(0);
}

/*-------------------------------------------------------------------------------------------------
  Install our handler for one signal. Remembers the previous handler for chaining. A signal that
  was set to SIG_IGN (e.g. SIGHUP under nohup) is left ignored, except for signals generated by
  faults, which can't meaningfully be ignored.
-------------------------------------------------------------------------------------------------*/
static void FlySigInstall(int sig, bool_t fFault)
{
  struct sigaction  sa;
  struct sigaction  old;

  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = FlySignalHandler;
  sigfillset(&sa.sa_mask);              // no other signal interrupts restore
  sa.sa_flags   = SA_RESTART;

  if(sigaction(sig, NULL, &old) != 0)
    return;
  if(old.sa_handler == FlySignalHandler)
    return;                             // already ours
  if(!fFault && old.sa_handler == SIG_IGN)
    return;
  if(sig > 0 && sig < FLYSIG_MAX_SIGS)
  {
    m_aOldAction[sig] = old;
    m_afHaveOld[sig]  = (old.sa_handler != SIG_DFL && old.sa_handler != SIG_IGN) ? TRUE : FALSE;
  }
  sigaction(sig, &sa, NULL);
}

/*-------------------------------------------------------------------------------------------------
  Set signal handlers for all fatal signals plus suspend/resume. Idempotent.
-------------------------------------------------------------------------------------------------*/
static void FlySigSetHandlers(void)
{
  unsigned  i;
  int       sig;

  for(i = 0; i < NumElements(m_aFatalSigs); ++i)
  {
    sig = m_aFatalSigs[i];
    FlySigInstall(sig, (sig == SIGBUS || sig == SIGFPE || sig == SIGILL || sig == SIGSEGV ||
                        sig == SIGABRT) ? TRUE : FALSE);
  }
  FlySigInstall(SIGTSTP, FALSE);
  FlySigInstall(SIGCONT, FALSE);
  m_fInstalled = TRUE;
}

/*-------------------------------------------------------------------------------------------------
  Reset the signal to its default action, unblock it and raise it. For a fault signal, returning
  from the handler would also re-execute the faulting instruction, but raise() makes it explicit.
-------------------------------------------------------------------------------------------------*/
static void FlySigRaiseDefault(int sig)
{
  struct sigaction  sa;
  sigset_t          set;

  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = SIG_DFL;
  sigemptyset(&sa.sa_mask);
  sigaction(sig, &sa, NULL);
  sigemptyset(&set);
  sigaddset(&set, sig);
  sigprocmask(SIG_UNBLOCK, &set, NULL);
  raise(sig);
}

/*-------------------------------------------------------------------------------------------------
  Suspend (ctrl-z): restore (e.g. cooked terminal), stop for real, then on SIGCONT resume.
-------------------------------------------------------------------------------------------------*/
static void FlySigSuspend(void)
{
  m_fSuspended = TRUE;
  FlySigRaiseDefault(SIGTSTP);     // stops here until SIGCONT (fg)

  // continued: re-install our SIGTSTP handler and resume (e.g. back to raw)
  FlySigInstall(SIGTSTP, FALSE);
  if(m_fSuspended)
  {
    m_fSuspended = FALSE;
    FlySigResumeAll(SIGCONT);
  }
}

/*-------------------------------------------------------------------------------------------------
  Chain to a handler that was installed before ours (if any)
-------------------------------------------------------------------------------------------------*/
static void FlySigChain(int sig)
{
  if(sig > 0 && sig < FLYSIG_MAX_SIGS && m_afHaveOld[sig])
  {
    if(m_aOldAction[sig].sa_flags & SA_SIGINFO)
      (*m_aOldAction[sig].sa_sigaction)(sig, NULL, NULL);
    else
      (*m_aOldAction[sig].sa_handler)(sig);
  }
}

/*-------------------------------------------------------------------------------------------------
  Message for each fatal signal
-------------------------------------------------------------------------------------------------*/
static const char * FlySigMsg(int sig)
{
  switch(sig)
  {
    case SIGABRT: return "\nCaught SIGABRT: usually caused by an abort() or assert()\n";
    case SIGBUS:  return "\nCaught SIGBUS: bus error, e.g. misaligned or unmapped memory access\n";
    case SIGFPE:  return "\nCaught SIGFPE: arithmetic exception, such as divide by zero\n";
    case SIGHUP:  return "\nCaught SIGHUP: terminal hangup (terminal window closed)\n";
    case SIGILL:  return "\nCaught SIGILL: illegal instruction\n";
    case SIGINT:  return "\nCaught SIGINT: interactive attention signal, probably a ctrl+c\n";
    case SIGQUIT: return "\nCaught SIGQUIT: quit request, probably a ctrl+\\\n";
    case SIGSEGV: return "\nCaught SIGSEGV: segfault\n";
    case SIGTERM: return "\nCaught SIGTERM: a termination request was sent to the program\n";
    default:      return "\nCaught signal\n";
  }
}

/*-------------------------------------------------------------------------------------------------
  Generic signal handler
-------------------------------------------------------------------------------------------------*/
static void FlySignalHandler(int sig)
{
  int exitCode   = 1;
  int savedErrno = errno;

  // resume after suspend: e.g. back into raw mode
  if(sig == SIGCONT)
  {
    if(m_fSuspended)
    {
      m_fSuspended = FALSE;
      FlySigResumeAll(sig);
    }
    FlySigChain(sig);
    errno = savedErrno;
    return;
  }

  // ALWAYS restore first (e.g. terminal back to cooked mode), before anything that may fail
  FlySigRestoreAll(sig);

  if(sig == SIGTSTP)
  {
    FlySigSuspend();
    errno = savedErrno;
    return;
  }

  // a fault inside the reporting below: don't loop, just die with the default action
  if(m_fInHandler)
    FlySigRaiseDefault(sig);
  m_fInHandler = TRUE;

  if(m_fReport)
  {
    // Best effort from here on (as before): flush so the message comes after earlier output.
    // The terminal has already been restored above, so this can't leave it in a bad state.
    fflush(stdout);
    FlySigPuts(FlySigMsg(sig));
    FlySigStackTrace();

    // user routine
    if(m_pfnSigOnExit)
      exitCode = (*m_pfnSigOnExit)(sig);
    _Exit(exitCode);
  }

  // not reporting: let any previously installed handler run, then die as if not caught
  FlySigChain(sig);
  FlySigRaiseDefault(sig);
  _Exit(128 + sig);   // not reached
}

/*!------------------------------------------------------------------------------------------------
  Register a function to restore state (e.g. the terminal) on any exit: normal exit (atexit), a
  fatal signal (SIGABRT, SIGBUS, SIGFPE, SIGHUP, SIGILL, SIGINT, SIGQUIT, SIGSEGV, SIGTERM) or
  suspend (SIGTSTP). The optional resume function is called on SIGCONT after a suspend.

  Both functions are called from signal handlers, so must be async-signal-safe and idempotent.
  Registering the same restore function again just updates its resume function.

  @param    pfnRestore    function to restore state, called with 0 (exit) or the signal number
  @param    pfnResume     NULL, or function to call on continue after suspend
  @return   TRUE if registered, FALSE if table full or pfnRestore is NULL
*///-----------------------------------------------------------------------------------------------
bool_t FlySigAddRestore(pfnFlySigRestore_t pfnRestore, pfnFlySigResume_t pfnResume)
{
  int     i;
  bool_t  fWorked = FALSE;

  if(pfnRestore)
  {
    for(i = 0; i < (int)m_nRestore; ++i)
    {
      if(m_aRestore[i].pfnRestore == pfnRestore)
      {
        m_aRestore[i].pfnResume = pfnResume;
        fWorked = TRUE;
        break;
      }
    }
    if(!fWorked && m_nRestore < FLYSIG_MAX_RESTORE)
    {
      // fill entry before bumping count, so a signal never sees a half-filled entry
      m_aRestore[m_nRestore].pfnRestore = pfnRestore;
      m_aRestore[m_nRestore].pfnResume  = pfnResume;
      m_nRestore = m_nRestore + 1;
      fWorked = TRUE;
    }
  }

  if(fWorked)
  {
    if(!m_fAtExit)
    {
      m_fAtExit = TRUE;
      atexit(FlySigAtExit);
    }
    if(!m_fInstalled)
      FlySigSetHandlers();
  }

  return fWorked;
}

/*!------------------------------------------------------------------------------------------------
  Unregister a restore function added with FlySigAddRestore(). Handlers stay installed.

  @param    pfnRestore    function previously registered
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlySigRemoveRestore(pfnFlySigRestore_t pfnRestore)
{
  int   i;

  for(i = 0; i < (int)m_nRestore; ++i)
  {
    if(m_aRestore[i].pfnRestore == pfnRestore)
    {
      // NULL first (handler skips NULL), then compact
      m_aRestore[i].pfnRestore = NULL;
      for(; i + 1 < (int)m_nRestore; ++i)
        m_aRestore[i] = m_aRestore[i + 1];
      m_nRestore = m_nRestore - 1;
      break;
    }
  }
}

/*!------------------------------------------------------------------------------------------------
  This causes signals to be caught and display a stack trace on signal exit.

  Any functions registered with FlySigAddRestore() are called first (e.g. to restore the
  terminal), then the reason and stack trace are printed to stdout, then the optional exit
  function is called. Its return value is the exit code. To avoid stdout and the stack trace
  altogether, call C library `signal()` AFTER calling `FlySigSetExit()`.

  Handles SIGABRT, SIGBUS, SIGFPE, SIGHUP, SIGILL, SIGINT, SIGQUIT, SIGSEGV, SIGTERM.
  SIGTSTP/SIGCONT (ctrl-z/fg) call the restore/resume functions and are otherwise default.

  @param    szProgName    usually argv[0]
  @param    pfnOnExit     function to call on exit, or NULL to just exit with code 1
  @return   none
*///-----------------------------------------------------------------------------------------------
void FlySigSetExit(const char *szProgName, pfnFlySigOnExit_t pfnOnExit)
{
  void   *callstack[2];

  m_pfnSigOnExit = pfnOnExit;
  m_szProgName   = szProgName;
  (void)m_szProgName;

  // glibc loads libgcc (which can malloc) on the 1st backtrace(); do it now, not in the handler
  (void)backtrace(callstack, 2);

  m_fReport = TRUE;
  FlySigSetHandlers();
}
