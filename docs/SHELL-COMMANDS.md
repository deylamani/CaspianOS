# CaspianOS shell commands

CaspianOS shell commands operate inside the kernel. File commands use CaspianFS.

## File commands
- `ls [PATH]` — list files or the immediate contents of a logical directory (`.` is root)
- `cat FILE` — print a file
- `grep TEXT FILE` — print lines containing TEXT
- `head FILE [LINES]` / `tail FILE [LINES]` — show first/last lines (default 10)
- `wc FILE` — count lines, words and bytes
- `find [PATH] [TEXT]` / `find -name TEXT` — search stored path names
- `stat FILE` — show file size and type
- `touch FILE` — create an empty file (CaspianFS does not track timestamps)
- `mkdir [-p] PATH` / `rmdir PATH` — create logical directories or remove an empty one
- `write FILE TEXT...` / `append FILE TEXT...`
- `cp FROM TO`, `mv FROM TO`, `rm FILE`
- `nano [FILE]` — edit a file

CaspianFS stores path strings in a flat file table rather than implementing a
directory tree or current working directory. `mkdir` records an empty `.keep`
marker to make a logical path visible; directory paths are limited to 25
characters so the marker fits CaspianFS's 31-character filename limit. There
is no `cd` or `pwd`.

## Package commands
- `cpk-get list [installed|available]` — list installed or available packages
- `cpk-get search [TERM]` — search package names and descriptions
- `cpk-get install NAME`, `cpk-get remove NAME`
- `cpk-get update [NAME|all]` — update one or all installed packages

CPK packages are local CaspianFS files, not network downloads. The stable
manifest/payload format, legacy compatibility, storage behavior, and limits are
documented in [CPK-PACKAGES.md](CPK-PACKAGES.md).

## System commands
- `uname [-a]` — OS/kernel identity
- `top` — one-shot resource summary (not a live process monitor)
- `mem`, `memtest`, `cpu`, `pci`, `drivers`, `uptime`, `neofetch`, `df`
- `help`, `history`, `clear`, `echo`, `version`, `calc`, `color`
- `reboot`, `shutdown`, `panic`

## Arguments

Arguments are separated by spaces or tabs. Use single or double quotes to keep
spaces inside one argument; quotes can be combined with unquoted text, and a
backslash escapes the next character except inside single quotes. For example:

```text
grep "boot sequence" README.TXT
cat "my notes.txt"
```

An unmatched quote or more than seven arguments is reported as an error. This
parsing is shared by the graphical Terminal and the shell.

Limitations: no process scheduler or process table exists yet, so `top` cannot show
per-process CPU/RAM usage.
