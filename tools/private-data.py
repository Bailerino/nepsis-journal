"""Audit the standard Nepsis data folder. Only --apply removes permissions."""

import argparse
from contextlib import contextmanager
import os
from pathlib import Path
import re
import stat
import sys


DAY = r"[0-9]{4}-[0-9]{2}-[0-9]{2}"
STAMP = DAY + r"_[0-9]{2}-[0-9]{2}-[0-9]{2}"
METADATA = {"nepsis.json", "intercessions.md", "commemorations.md",
            "confession-prep.md", "custom-quotes.md"}
DIRECTORY = os.O_DIRECTORY | os.O_NOFOLLOW | os.O_RDONLY


def kind(parent, name):
    if parent in ("root", "snapshot") and name == "entries":
        return "entries"
    if parent == "root" and name in ("backups", "unsaved"):
        return name
    if parent == "backups":
        if name == "replaced":
            return name
        if re.fullmatch(STAMP + r"(_before-restore)?|\.partial(-[A-Za-z0-9]{6})?", name):
            return "snapshot"
    if parent in ("root", "snapshot", "entries") and name in METADATA:
        return "file"
    if parent in ("entries", "unsaved", "snapshot") and re.fullmatch(DAY + r"\.md", name):
        return "file"
    if parent == "replaced" and re.fullmatch(DAY + "_replaced-" + STAMP + r"\.md", name):
        return "file"
    return None


@contextmanager
def opened(name, flags, parent=None):
    fd = os.open(name, flags, dir_fd=parent)
    try:
        yield fd
    finally:
        os.close(fd)


def check(path, apply):
    changes = skipped = 0

    def visit(fd, category):
        nonlocal changes, skipped
        info = os.fstat(fd)
        file = category == "file"
        if info.st_uid != os.getuid() or (file and (not stat.S_ISREG(info.st_mode) or info.st_nlink != 1)):
            skipped += 1
            return
        mode = stat.S_IMODE(info.st_mode)
        private = mode & (0o600 if file else 0o700)
        if mode != private:
            if apply:
                os.fchmod(fd, private)
            changes += 1
        if file:
            return
        for name in os.listdir(fd):
            child = kind(category, name)
            if not child:
                continue
            try:
                flags = DIRECTORY
                if child == "file":
                    if not stat.S_ISREG(os.stat(name, dir_fd=fd, follow_symlinks=False).st_mode):
                        skipped += 1
                        continue
                    flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
                with opened(name, flags, fd) as item:
                    visit(item, child)
            except OSError:
                skipped += 1

    # Open each component separately. Never follow links or change a parent.
    if not path.is_absolute() or ".." in path.parts:
        raise ValueError("Use an absolute data path without '..'.")
    fd = os.open("/", DIRECTORY)
    try:
        for component in path.parts[1:]:
            child = os.open(component, DIRECTORY, dir_fd=fd)
            os.close(fd)
            fd = child
        visit(fd, "root")
    finally:
        os.close(fd)
    return changes, skipped


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true", help="remove extra permissions")
    args = parser.parse_args()
    if os.getuid() == 0 or os.getenv("NEPSIS_DATA_DIR"):
        sys.exit("Run as the journal owner. Custom journal locations need manual review.")
    data = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share") / "nepsis"
    try:
        changes, skipped = check(data, args.apply)
    except FileNotFoundError:
        print("No standard Nepsis folder found.")
        return
    except (OSError, ValueError):
        sys.exit("Could not inspect the data folder. Check its location, links and permissions.")
    print(f"{'Restricted' if args.apply else 'Would restrict'} {changes} items. Skipped {skipped}.")
    if skipped:
        sys.exit("Review links, ownership and inaccessible items manually.")


if __name__ == "__main__":
    main()
