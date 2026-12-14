"""Where the phone app is. It lives in its own repository (flagapp), which only the tools that
rebuild or check the card data need: building and flashing the firmware doesn't."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def app_repo() -> Path:
    """The flagapp checkout: $FLAGAPP, or the folder `flagapp` next to this repository."""
    return Path(os.environ.get("FLAGAPP") or ROOT.parent / "flagapp").resolve()


def require_app() -> Path:
    repo = app_repo()
    if not (repo / "flaggapp" / "src").is_dir():
        sys.exit(f"The phone app isn't at {repo}. Set FLAGAPP to a checkout of the flagapp repository.")
    return repo
