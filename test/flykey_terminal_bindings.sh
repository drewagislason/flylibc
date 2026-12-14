#!/bin/bash
# flykey_terminal_bindings.sh - add xterm-style modified cursor key bindings to a macOS Terminal.app
# profile, so FlyKey/ned (and vim, tmux, ...) see Shift-, Ctrl-, Option-, Ctrl-Shift- and
# Option-Shift-arrows as distinct keys.
#
# usage: flykey_terminal_bindings.sh [options] [profile]
#   profile        Terminal profile name (default: Terminal's default profile)
#   --all          also bind Ctrl-Option(-Shift) arrows and Fn keys: Home, End, PgUp, PgDn
#                  (Fn-Left/Right/Up/Down on a MacBook) and Forward Delete (Fn-Delete), plain and
#                  with Shift/Ctrl/Option/Ctrl-Shift/Option-Shift. Plain Home/End/PgUp/PgDn then go
#                  to the program instead of scrolling Terminal's window.
#   --xterm-option-lr  Option-Left/Right send \033[1;3D / \033[1;3C instead of \033b / \033f
#                  (both decode as Alt-Left/Right in FlyKey; \033b/\033f also move by word in shells)
#   --dry-run      show what would change; change nothing
#   --on-quit      wait (in the background) until Terminal quits, then apply and reopen Terminal.
#                  Use this when running from Terminal itself.
#   --force        apply even though Terminal is running (it may overwrite the change on quit)
#   --restore [file]  restore Terminal preferences from a backup (latest if no file given)
#   --list         list Terminal profiles
#   --dump         print the bindings this script would write (term_key|send|name), change nothing.
#                  Combine with --all / --xterm-option-lr. Reads flykey_sequences.tsv (next to the
#                  script, or FLYKEY_SEQUENCES). No macOS or Terminal needed. This is what
#                  test/test_decode_key runs.
#   --verify       check the named profile's keyMapBoundKeys against the table; change nothing.
#                  Exit 0 if every expected binding is present and correct, 1 if any is missing or
#                  different, 2 on a usage/profile error. Safe to run while Terminal is open.
#   -h, --help     this help
#
# Works with bash 3.2 (macOS /bin/bash). Run it with bash even if your shell is zsh.
# The script lives in flylibc/test, next to flykey_sequences.tsv. It finds the TSV in its own
# folder (or uses FLYKEY_SEQUENCES), wherever it is run from.
# Bindings come from flykey_sequences.tsv.
# Backups: ~/.flykey_terminal_backups/com.apple.Terminal.<date>.plist (restore with --restore).

set -u

DOMAIN="com.apple.Terminal"
PREFS="$HOME/Library/Preferences/$DOMAIN.plist"
BACKUP_DIR="$HOME/.flykey_terminal_backups"
# overridable for testing on non-macOS
PLISTBUDDY="${PLISTBUDDY:-/usr/libexec/PlistBuddy}"
DEFAULTS="${DEFAULTS:-defaults}"
PGREP="${PGREP:-pgrep}"
OPEN="${OPEN:-open}"

ESC=$(printf '\033')

opt_all=0
opt_xterm_lr=0
opt_dry=0
opt_on_quit=0
opt_force=0
opt_wait=0
opt_restore=0
opt_list=0
opt_dump=0
opt_verify=0
restore_file=""
profile=""

die()  { printf 'error: %s\n' "$*" >&2; exit 1; }
info() { printf '%s\n' "$*"; }

usage()
{
  sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
  exit "${1:-0}"
}

# ---- bindings (from flykey_sequences.tsv) -------------------------------------------------------
# Terminal.app keyMapBoundKeys key = <modifiers><unicode function key>, modifiers in order
# ~ (Option) ^ (Control) $ (Shift); value = the text to send, with a literal ESC character.
# Each line printed: key|value-with-\033|description

emit()  { printf '%s|%s|%s\n' "$1" "$2" "$3"; }

find_table()
{
  local d
  if [ -n "${FLYKEY_SEQUENCES:-}" ]; then
    [ -f "$FLYKEY_SEQUENCES" ] || die "FLYKEY_SEQUENCES is not a file: $FLYKEY_SEQUENCES"
    printf '%s\n' "$FLYKEY_SEQUENCES"
    return
  fi
  d=$(cd "$(dirname -- "$0")" && pwd) || die "cannot resolve script directory"
  [ -f "$d/flykey_sequences.tsv" ] || die "cannot find flykey_sequences.tsv next to $0 (or set FLYKEY_SEQUENCES)"
  printf '%s\n' "$d/flykey_sequences.tsv"
}

bindings()
{
  local table name code seq send term_key bind label tmux sval tab
  table=$(find_table)
  tab=$(printf '\t')
  while IFS="$tab" read -r name code seq send term_key bind label tmux || [ -n "${name:-}" ]; do
    case $name in ''|\#*) continue ;; esac
    # empty optional columns are stored as "-" so bash read does not collapse adjacent tabs
    [ "$send" = "-" ] && send=""
    [ "$term_key" = "-" ] && term_key=""
    [ "$label" = "-" ] && label=""
    : "$code" "$tmux"
    [ -n "$term_key" ] || continue
    if [ "$bind" = "default" ]; then
      :
    elif [ $opt_all -eq 1 ] && [ "$bind" = "all" ]; then
      :
    else
      continue
    fi
    sval=$send
    if [ $opt_xterm_lr -eq 1 ] && [ -n "$seq" ] && [ "$send" != "$seq" ]; then
      sval=$seq
    fi
    [ -n "$label" ] || label=$name
    emit "$term_key" "$sval" "$label"
  done < "$table"
}

# \033 text -> real ESC character
unescape() { printf '%s' "${1//\\033/$ESC}"; }

# ---- plist helpers ------------------------------------------------------------------------------
pb() { "$PLISTBUDDY" -c "$1" "$2" 2>/dev/null </dev/null; }

terminal_running() { "$PGREP" -x Terminal >/dev/null 2>&1; }

default_profile()
{
  "$DEFAULTS" read "$DOMAIN" "Default Window Settings" 2>/dev/null
}

list_profiles()
{
  local tmp
  tmp=$(mktemp "${TMPDIR:-/tmp}/flykey.XXXXXX") || die "mktemp failed"
  "$DEFAULTS" export "$DOMAIN" "$tmp" || die "cannot export $DOMAIN"
  pb "Print :'Window Settings'" "$tmp" | sed -n 's/^    \([^ ].*\) = Dict {$/\1/p'
  rm -f "$tmp"
}

backup()
{
  local stamp file
  stamp=$(date +%Y%m%d-%H%M%S)
  mkdir -p "$BACKUP_DIR" || die "cannot create $BACKUP_DIR"
  file="$BACKUP_DIR/$DOMAIN.$stamp.plist"
  "$DEFAULTS" export "$DOMAIN" "$file" || die "backup (defaults export) failed"
  [ -f "$PREFS" ] && cp -p "$PREFS" "$BACKUP_DIR/$DOMAIN.$stamp.raw.plist"
  info "Backup:  $file"
  info "Restore: bash $0 --restore '$file'"
}

latest_backup()
{
  local f latest=""
  for f in "$BACKUP_DIR/$DOMAIN".*.plist; do
    case $f in *.raw.plist) continue ;; esac
    [ -f "$f" ] && latest=$f
  done
  printf '%s' "$latest"
}

# ---- apply --------------------------------------------------------------------------------------
apply()
{
  local tmp base key sval val desc cur n_add=0 n_set=0 n_same=0 n_fail=0

  tmp=$(mktemp "${TMPDIR:-/tmp}/flykey.XXXXXX") || die "mktemp failed"
  # export from cfprefsd (not the file on disk, which may be stale)
  "$DEFAULTS" export "$DOMAIN" "$tmp" || die "cannot export $DOMAIN preferences"

  base=":'Window Settings':'$profile'"
  pb "Print $base" "$tmp" >/dev/null || { rm -f "$tmp"; die "profile '$profile' not found (see --list)"; }
  if ! pb "Print $base:keyMapBoundKeys" "$tmp" >/dev/null; then
    [ $opt_dry -eq 1 ] || pb "Add $base:keyMapBoundKeys dict" "$tmp" || die "cannot add keyMapBoundKeys"
  fi

  info "Profile '$profile':"
  while IFS='|' read -r key sval desc; do
    val=$(unescape "$sval")
    cur=$(pb "Print $base:keyMapBoundKeys:'$key'" "$tmp") || cur="<none>"
    if [ "$cur" = "$val" ]; then
      n_same=$((n_same + 1)); printf '  %-8s %-14s %-26s (already set)\n' "$key" "$sval" "$desc"
      continue
    fi
    printf '  %-8s %-14s %-26s was: %s\n' "$key" "$sval" "$desc" "$(printf '%s' "$cur" | sed "s/$ESC/\\\\033/g")"
    [ $opt_dry -eq 1 ] && continue
    if [ "$cur" = "<none>" ]; then
      if pb "Add $base:keyMapBoundKeys:'$key' string $val" "$tmp"; then n_add=$((n_add + 1)); fi
    else
      if pb "Set $base:keyMapBoundKeys:'$key' $val" "$tmp"; then n_set=$((n_set + 1)); fi
    fi
    # verify
    cur=$(pb "Print $base:keyMapBoundKeys:'$key'" "$tmp") || cur=""
    [ "$cur" = "$val" ] || { n_fail=$((n_fail + 1)); printf '  ** %s did not verify\n' "$key" >&2; }
  done <<EOT
$(bindings)
EOT

  if [ $opt_dry -eq 1 ]; then
    info "Dry run: nothing changed. ($n_same already set)"
    rm -f "$tmp"; return 0
  fi
  [ $n_fail -eq 0 ] || { rm -f "$tmp"; die "$n_fail binding(s) failed; preferences NOT changed"; }

  "$DEFAULTS" import "$DOMAIN" "$tmp" || { rm -f "$tmp"; die "defaults import failed"; }
  rm -f "$tmp"
  info "Done: $n_add added, $n_set changed, $n_same already set. Start Terminal to use them."
}

verify()
{
  local tmp base key sval val desc cur n_ok=0 n_miss=0 n_wrong=0

  tmp=$(mktemp "${TMPDIR:-/tmp}/flykey.XXXXXX") || die "mktemp failed"
  "$DEFAULTS" export "$DOMAIN" "$tmp" || { rm -f "$tmp"; die "cannot export $DOMAIN preferences"; }

  base=":'Window Settings':'$profile'"
  if ! pb "Print $base" "$tmp" >/dev/null; then
    rm -f "$tmp"
    info "error: profile '$profile' not found (see --list)"
    exit 2
  fi

  info "Verify profile '$profile':"
  while IFS='|' read -r key sval desc; do
    val=$(unescape "$sval")
    cur=$(pb "Print $base:keyMapBoundKeys:'$key'" "$tmp") || cur="<none>"
    if [ "$cur" = "$val" ]; then
      n_ok=$((n_ok + 1))
      printf '  ok      %-8s %s\n' "$key" "$sval"
    elif [ "$cur" = "<none>" ]; then
      n_miss=$((n_miss + 1))
      printf '  missing %-8s %s\n' "$key" "$sval"
    else
      n_wrong=$((n_wrong + 1))
      printf '  wrong   %-8s expected %s  got %s\n' "$key" "$sval" "$(printf '%s' "$cur" | sed "s/$ESC/\\033/g")"
    fi
  done <<EOT
$(bindings)
EOT
  rm -f "$tmp"
  info "ok $n_ok, missing $n_miss, wrong $n_wrong"
  if [ $((n_miss + n_wrong)) -ne 0 ]; then
    exit 1
  fi
}

restore()
{
  local f=$restore_file
  [ -n "$f" ] || f=$(latest_backup)
  if [ -z "$f" ] || [ ! -f "$f" ]; then
    die "no backup found (looked in $BACKUP_DIR)"
  fi
  if [ $opt_dry -eq 1 ]; then info "Dry run: would restore $f"; return 0; fi
  backup                                  # so a restore can be undone too
  "$DEFAULTS" import "$DOMAIN" "$f" || die "defaults import failed"
  info "Restored Terminal preferences from $f"
}

# ---- main ---------------------------------------------------------------------------------------
while [ $# -gt 0 ]; do
  case $1 in
    --all)              opt_all=1 ;;
    --xterm-option-lr)  opt_xterm_lr=1 ;;
    --dry-run|-n)       opt_dry=1 ;;
    --on-quit)          opt_on_quit=1 ;;
    --wait-quit)        opt_wait=1 ;;     # internal (used by --on-quit)
    --force)            opt_force=1 ;;
    --list)             opt_list=1 ;;
    --dump)             opt_dump=1 ;;
    --verify)           opt_verify=1 ;;
    --restore)          opt_restore=1
                        if [ $# -gt 1 ] && [ "${2#-}" = "$2" ]; then restore_file=$2; shift; fi ;;
    -h|--help)          usage 0 ;;
    -*)                 printf 'unknown option %s\n\n' "$1" >&2; usage 1 ;;
    *)                  profile=$1 ;;
  esac
  shift
done

if [ $opt_dump -eq 1 ]; then
  bindings
  exit 0
fi

if [ "$(uname -s)" != "Darwin" ] && [ -z "${FLYKEY_TEST:-}" ]; then
  die "this script is for macOS Terminal.app"
fi
[ -x "$PLISTBUDDY" ] || die "$PLISTBUDDY not found"

if [ $opt_list -eq 1 ]; then list_profiles; exit 0; fi

if [ $opt_restore -eq 0 ]; then
  [ -n "$profile" ] || profile=$(default_profile)
  [ -n "$profile" ] || profile="Basic"
  case $profile in *"'"*|*:*) die "profile names containing ' or : are not supported" ;; esac
fi

# Terminal rewrites its preferences when it quits, so change them only while it is not running
if [ $opt_dry -eq 0 ] && [ $opt_verify -eq 0 ] && [ $opt_force -eq 0 ] && terminal_running; then
  if [ $opt_on_quit -eq 1 ]; then
    log="$BACKUP_DIR/last-run.log"
    mkdir -p "$BACKUP_DIR"
    args=(--wait-quit)
    [ $opt_all -eq 1 ] && args+=(--all)
    [ $opt_xterm_lr -eq 1 ] && args+=(--xterm-option-lr)
    if [ $opt_restore -eq 1 ]; then args+=(--restore); [ -n "$restore_file" ] && args+=("$restore_file"); fi
    [ -n "$profile" ] && args+=("$profile")
    nohup bash "$0" "${args[@]}" >"$log" 2>&1 </dev/null &
    disown 2>/dev/null || true
    info "Waiting in the background. Now quit Terminal (Cmd-Q); it will reopen with the change."
    info "Log: $log"
    exit 0
  elif [ $opt_wait -eq 1 ]; then
    while terminal_running; do sleep 1; done
    sleep 2
  else
    die "Terminal is running and would overwrite the change when it quits.
  Use --on-quit (then quit Terminal), run from another terminal app (e.g. iTerm2),
  or --dry-run to preview. --force applies anyway (not recommended)."
  fi
fi

if [ $opt_restore -eq 1 ]; then
  restore
elif [ $opt_verify -eq 1 ]; then
  verify
else
  [ $opt_dry -eq 1 ] || backup
  apply
fi

if [ $opt_wait -eq 1 ]; then
  "$OPEN" -a Terminal
fi
exit 0
