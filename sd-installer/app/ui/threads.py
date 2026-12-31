from __future__ import annotations

from typing import Any

from PySide6.QtCore import QThread, Signal

from ..core.sd_manager import (
    ConflictError,
    InstallFailed,
    SDCardError,
    SDCardManager,
)
from ..core.upstream_update import UpstreamUpdater


class SDInstallThread(QThread):
    log = Signal(str)
    progress = Signal(int, int, str)
    succeeded = Signal(dict)
    failed = Signal(str, str, bool)  # message, backup id, rolled_back

    def __init__(self, manager: SDCardManager, target: str):
        super().__init__()
        self.manager = manager
        self.target = target

    def run(self) -> None:
        try:
            result = self.manager.install(
                self.target,
                log=lambda m: self.log.emit(m),
                progress=lambda done, total, text: self.progress.emit(done, total, text),
            )
            self.succeeded.emit(result)
        except InstallFailed as exc:
            self.failed.emit(str(exc), exc.backup_id or "", bool(exc.rolled_back))
        except (SDCardError, OSError) as exc:
            self.failed.emit(str(exc), "", False)
        except Exception as exc:  # last-resort guard: never crash the GUI thread
            self.failed.emit(f"未预期的写入错误：{type(exc).__name__}: {exc}", "", False)


class SDRollbackThread(QThread):
    log = Signal(str)
    progress = Signal(int, int, str)
    succeeded = Signal(dict)
    failed = Signal(str)

    def __init__(self, manager: SDCardManager, backup_id: str, target: str,
                 *, allow_different_card: bool = False):
        super().__init__()
        self.manager = manager
        self.backup_id = backup_id
        self.target = target
        self.allow_different_card = allow_different_card

    def run(self) -> None:
        try:
            result = self.manager.rollback(
                self.backup_id, self.target,
                allow_different_card=self.allow_different_card,
                log=lambda m: self.log.emit(m),
            )
            self.succeeded.emit(result)
        except (SDCardError, OSError) as exc:
            self.failed.emit(str(exc))
        except Exception as exc:
            self.failed.emit(f"未预期的回滚错误：{type(exc).__name__}: {exc}")


class UpstreamUpdateThread(QThread):
    """Background check/download/apply of the private upstream repo overlay.

    Purely local bookkeeping + optional GitHub network; it never touches the
    camera or the SD card.
    """

    log = Signal(str)
    succeeded = Signal(dict)
    failed = Signal(str)

    def __init__(self, updater: UpstreamUpdater, *, force: bool = True, release_manager=None):
        super().__init__()
        self.updater = updater
        self.force = force
        self.release_manager = release_manager

    def run(self) -> None:
        try:
            result = self.updater.check_and_apply(force=self.force, log=self.log.emit)
            if self.release_manager is not None:
                release_result = self.release_manager.check_auto_update(
                    force=self.force, log=self.log.emit)
                result = dict(result)
                result["release"] = release_result
            self.succeeded.emit(result)
        except Exception as exc:
            self.failed.emit(str(exc))


class ReleaseVersionThread(QThread):
    """Background catalog refresh / manual version apply / auto-upgrade check."""

    log = Signal(str)
    succeeded = Signal(dict)
    failed = Signal(str)

    def __init__(self, manager, action: str, *, version: str | None = None,
                 force: bool = True):
        super().__init__()
        self.manager = manager
        self.action = action
        self.version = version
        self.force = force

    def run(self) -> None:
        try:
            if self.action == "refresh":
                result = self.manager.refresh_catalog(force=True, log=self.log.emit)
            elif self.action == "apply":
                result = self.manager.apply_version(
                    str(self.version or ""), source="manual", log=self.log.emit)
            elif self.action == "auto":
                result = self.manager.check_auto_update(force=self.force, log=self.log.emit)
            else:
                raise ValueError(f"unknown release action: {self.action}")
            self.succeeded.emit(result)
        except Exception as exc:
            self.failed.emit(str(exc))


class FeaturesFetchThread(QThread):
    """Fetch latest upstream feature manifest from GitHub (cache on failure)."""

    succeeded = Signal(dict)
    failed = Signal(str)

    def run(self) -> None:
        try:
            from ..core.upstream_features import fetch_upstream_features
            self.succeeded.emit(fetch_upstream_features())
        except Exception as exc:
            self.failed.emit(str(exc))


class LutRepoListThread(QThread):
    succeeded = Signal(list)
    failed = Signal(str)

    def __init__(self, client, query: str = ""):
        super().__init__()
        self.client = client
        self.query = query

    def run(self) -> None:
        try:
            # Fetch every page: the server defaults to 24 items per page, so a
            # single list_packs() call would silently hide the rest of the repo.
            self.succeeded.emit(self.client.list_all_packs(self.query))
        except Exception as exc:
            self.failed.emit(str(exc))


class LutRepoDownloadThread(QThread):
    succeeded = Signal(dict)
    failed = Signal(str)

    def __init__(self, client, pack: dict, dest_dir):
        super().__init__()
        self.client = client
        self.pack = pack
        self.dest_dir = dest_dir

    def run(self) -> None:
        try:
            self.succeeded.emit(self.client.download_pack(self.pack, self.dest_dir))
        except Exception as exc:
            self.failed.emit(str(exc))


class AppUpdateCheckThread(QThread):
    succeeded = Signal(dict)
    failed = Signal(str)

    def run(self) -> None:
        try:
            from ..core.app_update import check_for_app_update
            self.succeeded.emit(check_for_app_update())
        except Exception as exc:
            self.failed.emit(str(exc))


class AppUpdateDownloadThread(QThread):
    progress = Signal(int, int)
    succeeded = Signal(dict)
    failed = Signal(str)

    def __init__(self, info: dict):
        super().__init__()
        self.info = info

    def run(self) -> None:
        try:
            from ..core.app_update import download_update
            self.succeeded.emit(download_update(
                self.info, progress=lambda done, total: self.progress.emit(done, total)
            ))
        except Exception as exc:
            self.failed.emit(str(exc))
