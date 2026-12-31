from __future__ import annotations

import html
import json
import logging
import os
import shutil
import time
from pathlib import Path
from typing import Any

from PySide6.QtCore import QSettings, QSize, Qt, QThread, QTimer, QUrl
from PySide6.QtGui import QBrush, QColor, QDesktopServices, QFont, QStandardItem, QStandardItemModel
from PySide6.QtWidgets import (
    QAbstractItemView,
    QApplication,
    QCheckBox,
    QComboBox,
    QDialog,
    QFileDialog,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QHeaderView,
    QLabel,
    QLineEdit,
    QMainWindow,
    QMessageBox,
    QPlainTextEdit,
    QPushButton,
    QScrollArea,
    QSizePolicy,
    QStackedWidget,
    QTabWidget,
    QTableWidget,
    QTableWidgetItem,
    QTextBrowser,
    QVBoxLayout,
    QWidget,
)

from ..core import runtime
from ..core.camera_worker import CameraWorker, is_admin, relaunch_elevated
from ..core import app_update, error_report, lut_repo, lut_tools, release_versions, upstream_features
from ..core.release_versions import default_release_manager
from ..core.lut_worker import LutWorker
from ..core.sidecar_worker import SidecarSession, SidecarWorker
from ..core.sd_manager import (
    ConflictError,
    SDCardError,
    SDCardManager,
    TargetError,
    load_payload,
    sha256_file,
)
from ..core.upstream_update import default_updater
from .dialogs import (
    CameraConfirmDialog,
    RollbackConfirmDialog,
    SDConfirmDialog,
)
from .theme import COLORS, app_icon, asset_path, logo_pixmap
from .threads import (
    AppUpdateCheckThread,
    AppUpdateDownloadThread,
    FeaturesFetchThread,
    LutRepoDownloadThread,
    LutRepoListThread,
    SDInstallThread,
    SDRollbackThread,
    ReleaseVersionThread,
    UpstreamUpdateThread,
)
from .widgets import (
    Banner,
    Card,
    DriveRow,
    InlineProgress,
    LutDropArea,
    LogBox,
    Pill,
    StepCard,
    label,
)

log = logging.getLogger("a7r3sd")

NAV_TREE = [
    ("固化管理", "01", [("home", "存储卡固化"), ("backups", "备份与回滚")]),
    ("相机工具", "02", [("inject", "一键注入"), ("camera", "相机入口"),
                         ("receive", "照片接收"), ("status", "状态诊断")]),
    ("内容工坊", "03", [("lut", "LUT 工坊"), ("sfx", "快门音效")]),
    ("资源与帮助", "04", [("resources", "资源包"), ("features", "上游功能"),
                           ("manual", "使用说明")]),
]
VIEWS = [(key, title, num) for _group, num, children in NAV_TREE for key, title in children]
VIEW_KEYS = {key for key, _title, _num in VIEWS}
VIEW_GROUP = {key: group for group, _num, children in NAV_TREE for key, _title in children}

FILE_NOTES = {
    "A7R3EXT/PLUGIN.SO": "拓展菜单主插件，启动时加载进内存",
    "A7R3EXT/FL4.KO": "LUT / B门 / 4:3 / 视频等功能内核模块",
    "A7R3EXT/LUT_PRB.KO": "只读探针，校验通过后才加载 FL4.KO",
    "A7R3EXT/A7R3_DMA.KO": "DMA 辅助内核模块",
    "A7R3EXT/DUALHUD.BIN": "水平仪 + 直方图同显载荷（V1 回退）",
    "A7R3EXT/DUALHUD2.BIN": "双显 V2 更完整载荷",
    "A7R3EXT/README.txt": "SD 卡上的操作提示",
    "LUT/default-18.bin": "内置 18 组影调风格包",
    "LUT/a7r3-log-rec709.zplook": "S-Log / HLG 还原包",
}

BACKUP_STATUS = {
    "committed": ("已提交 · 可回滚", "success"),
    "restored": ("已回滚", "neutral"),
    "rolled_back": ("写入失败 · 已自动回退", "neutral"),
    "applying": ("中途中断 · 可重试恢复", "danger"),
    "recovery_required": ("回滚未完成 · 需重试", "danger"),
    "preparing": ("准备中 · 不可用", "warning"),
}

BACKUP_STATUS_SHORT = {
    "committed": "可回滚",
    "restored": "已回滚",
    "rolled_back": "自动回退",
    "applying": "可恢复",
    "recovery_required": "需重试",
    "preparing": "准备中",
}


def fmt_size(n: int | float | None) -> str:
    if n is None:
        return "—"
    n = float(n)
    if n < 1024:
        return f"{int(n)} B"
    if n < 1024 * 1024:
        return f"{n / 1024:.1f} KB"
    if n < 1024 ** 3:
        return f"{n / 1024 / 1024:.2f} MB"
    return f"{n / 1024 ** 3:.1f} GB"


def fmt_time(iso: str) -> str:
    if not iso:
        return "—"
    try:
        return iso[:19].replace("T", " ")
    except Exception:
        return iso


def extract_camera_summary(lines: list[str]) -> list[str]:
    prefixes = ("/etc/A7R3PRE.SO", "/etc/ld.so.preload", "/etc/a7r3_off",
                "/dev/nflasha5 64B", "im.elf (PID")
    found: list[str] = []
    for raw in lines:
        line = raw.strip()
        for prefix in prefixes:
            if line.startswith(prefix) and ":" in line:
                found.append(" ".join(line.split()))
                break
    return found[-5:]


class MainWindow(QMainWindow):
    def __init__(self, initial_view: str = "home"):
        super().__init__()
        self.setWindowTitle(runtime.APP_NAME)
        self.setWindowIcon(app_icon())
        self.resize(1260, 840)
        self.setMinimumSize(1060, 700)

        self.bundled_meta = runtime.load_meta()
        self.meta = dict(self.bundled_meta)
        self.settings = QSettings("A7R3SDTool", "Installer")
        self.lut_repo_custom_url = str(self.settings.value("lutRepoUrl", "") or "").strip()
        self.test_target = runtime.test_target_from_env()
        self.test_mode = self.test_target is not None
        # Ask the updater first: it initializes/uses the private overlay of the
        # upstream repository, then tells us which payload + worker root is active.
        self.updater = default_updater()
        self._overlay_error = ""
        try:
            self.updater.ensure_overlay()
        except Exception as exc:
            self._overlay_error = str(exc)
            log.warning("upstream overlay init failed; using bundled runtime: %s", exc)
        # Release-version manager: selects which upstream Release's memory
        # injection file (PLUGIN.SO) the private overlay payload uses.
        # The newest stable Release is bundled at build time (currently v3.6.1);
        # online checks auto-upgrade to the latest stable Release.
        self.release_manager = None
        if not self._overlay_error:
            try:
                self.release_manager = default_release_manager()
                self.release_manager.ensure_ready()
                self.updater.payload_postprocess = self.release_manager.postprocess_payload
            except Exception as exc:
                self.release_manager = None
                self._overlay_error = f"上游版本管理初始化失败：{exc}"
                log.warning("release version manager init failed: %s", exc)
        self.payload_root = self.updater.active_payload_root()
        self.manager = SDCardManager(
            self.payload_root, runtime.backup_root(),
            allow_test_targets=self.test_mode,
            test_target=self.test_target,
        )
        self.payload = self.manager.payload_info()
        self.meta = self.updater.effective_meta(self.bundled_meta)
        self.selected_root: str | None = None
        self.drive_rows: list[DriveRow] = []
        self.show_all_drives = False
        self.sd_plan: dict[str, Any] | None = None
        self.sd_ready = False
        self.planned_root: str | None = None
        self.camera_entry_ready: bool | None = None
        self.current_view = "home"
        self.sd_thread: SDInstallThread | None = None
        self.rollback_thread: SDRollbackThread | None = None
        self.backups: list[dict[str, Any]] = []
        self.selected_backup_id: str | None = None
        self.backup_detail: dict[str, Any] | None = None
        self.rollback_busy = False
        self.camera_busy = False
        self.camera_action = ""
        self.camera_worker: CameraWorker | None = None
        self.camera_log_lines: list[str] = []
        self.lut_files: list[Path] = []
        self.lut_source_overrides: dict[str, str] = {}
        self.lut_prebuilt_pack: Path | None = None
        self.lut_busy = False
        self.lut_worker: LutWorker | None = None
        self.lut_install_thread: SDInstallThread | None = None
        self.lut_install_manager: SDCardManager | None = None
        self.lut_target_root: str | None = None
        self.lut_repo_client: lut_repo.LutRepositoryClient | None = None
        self.lut_repo_packs: list[dict[str, Any]] = []
        self.lut_repo_thread: QThread | None = None
        self.lut_repo_busy = False
        self.features_data: dict[str, Any] | None = None
        self.features_thread: FeaturesFetchThread | None = None
        self.features_loading = False
        self.features_loaded_once = False
        self.app_update_info: dict[str, Any] | None = None
        self.app_update_busy = False
        self.app_update_thread: QThread | None = None
        self.app_update_downloaded: Path | None = None
        self.admin_state = is_admin()
        self._closing = False
        self.auto_update_enabled = True
        self.error_report_enabled = True
        self.update_busy = False
        self.update_thread: UpstreamUpdateThread | None = None
        self.update_status_kind = "neutral"
        self.update_status_title = "等待检查"
        self.update_status_detail = ""
        self._update_last_manual = False
        self.release_catalog: dict[str, Any] = {
            "releases": [], "source": "", "fetched_at": "", "error": "",
        }
        self.release_versions: list[dict[str, Any]] = []
        self.release_busy = False
        self.release_thread: ReleaseVersionThread | None = None
        self.release_status_text = ""
        self.release_status_kind = "neutral"
        self._sidecar_workers: list[SidecarWorker] = []
        self.sidecar_session: SidecarSession | None = None
        self._receive_pending: tuple[int, str] | None = None
        self.receive_busy = False
        self.ptp_running = False
        self.ftp_running = False

        self._build_ui()
        self._load_settings()
        error_report.set_enabled(self.error_report_enabled)
        if not self.test_mode:
            error_report.flush_pending_async()
        self._reset_update_status_for_current_state()
        self._refresh_meta_ui()
        self.update_admin_ui()
        self.refresh_drives(auto_select=True)
        self.refresh_backups()
        self.goto(initial_view if initial_view in VIEW_KEYS else "home")
        if (self.auto_update_enabled and not self.test_mode and not self._overlay_error
                and not os.environ.get("A7R3_SD_DISABLE_UPDATE")):
            QTimer.singleShot(1200, lambda: self.start_update(auto=True))
        if not self.test_mode and not os.environ.get("A7R3_SD_DISABLE_APP_UPDATE"):
            QTimer.singleShot(2600, lambda: self._check_app_update(auto=True))

    # ------------------------------------------------------------------ UI
    def _build_ui(self) -> None:
        root = QWidget()
        root.setObjectName("root")
        self.setCentralWidget(root)
        layout = QHBoxLayout(root)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        layout.addWidget(self._build_sidebar())
        self.stack = QStackedWidget()
        layout.addWidget(self.stack, 1)
        self.pages: dict[str, QWidget] = {}
        for key, builder in [
            ("home", self._build_home_page),
            ("lut", self._build_lut_page),
            ("resources", self._build_resources_page),
            ("features", self._build_features_page),
            ("camera", self._build_camera_page),
            ("backups", self._build_backups_page),
            ("manual", self._build_manual_page),
            ("inject", self._build_inject_page),
            ("status", self._build_status_page),
            ("sfx", self._build_sfx_page),
            ("receive", self._build_receive_page),
        ]:
            page = builder()
            self.pages[key] = page
            self.stack.addWidget(page)

    def _build_sidebar(self) -> QFrame:
        side = QFrame()
        side.setObjectName("sidebar")
        side.setFixedWidth(242)
        layout = QVBoxLayout(side)
        layout.setContentsMargins(20, 22, 20, 20)
        layout.setSpacing(10)

        brand = QHBoxLayout()
        brand.setContentsMargins(0, 0, 0, 0)
        brand.setSpacing(11)
        logo = QLabel()
        logo.setPixmap(logo_pixmap(44))
        logo.setFixedSize(44, 44)
        brand.addWidget(logo)
        titles = QVBoxLayout()
        titles.setContentsMargins(0, 0, 0, 0)
        titles.setSpacing(1)
        title = label("A7R3 一键固化器", "brandTitle")
        sub_row = QHBoxLayout()
        sub_row.setContentsMargins(0, 0, 0, 0)
        sub_row.setSpacing(6)
        sub = label("SD Card Studio", "brandSub")
        badge = QLabel(f"v{runtime.APP_VERSION}")
        badge.setObjectName("sidebarVersionBadge")
        badge.setAlignment(Qt.AlignmentFlag.AlignCenter)
        sub_row.addWidget(sub)
        sub_row.addWidget(badge)
        sub_row.addStretch(1)
        titles.addWidget(title)
        titles.addLayout(sub_row)
        brand.addLayout(titles, 1)
        layout.addLayout(brand)
        layout.addSpacing(12)

        section = QLabel("功能菜单")
        section.setStyleSheet("color:#6F8EB8;font-size:10px;font-weight:700;letter-spacing:1.5px;padding-left:8px;")
        layout.addWidget(section)
        layout.addSpacing(2)

        self.nav_buttons: dict[str, QPushButton] = {}
        self.nav_group_buttons: dict[str, QPushButton] = {}
        self.nav_group_children: dict[str, QWidget] = {}
        self.nav_expanded: dict[str, bool] = {g: (g == NAV_TREE[0][0]) for g, _n, _c in NAV_TREE}
        nav_scroll = QScrollArea()
        nav_scroll.setWidgetResizable(True)
        nav_scroll.setFrameShape(QFrame.Shape.NoFrame)
        nav_scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        nav_scroll.setStyleSheet("QScrollArea{background:transparent;border:none;} QScrollArea>QWidget>QWidget{background:transparent;}")
        nav_inner = QWidget()
        nav_layout = QVBoxLayout(nav_inner)
        nav_layout.setContentsMargins(0, 0, 0, 0)
        nav_layout.setSpacing(2)
        for group_title, num, children in NAV_TREE:
            gbtn = QPushButton(f"{num}  {group_title}")
            gbtn.setObjectName("navGroupButton")
            gbtn.setCursor(Qt.CursorShape.PointingHandCursor)
            gbtn.setFixedHeight(34)
            gbtn.setStyleSheet(
                "QPushButton{text-align:left;padding:6px 8px;border:none;background:transparent;"
                "color:#9FBEE6;font-size:12px;font-weight:700;letter-spacing:0.5px;}"
                "QPushButton:hover{color:#FFFFFF;}")
            gbtn.clicked.connect(lambda _checked=False, g=group_title: self._toggle_nav_group(g))
            nav_layout.addWidget(gbtn)
            self.nav_group_buttons[group_title] = gbtn
            container = QWidget()
            cl = QVBoxLayout(container)
            cl.setContentsMargins(12, 0, 0, 4)
            cl.setSpacing(1)
            for key, title_text in children:
                btn = QPushButton(f"  {title_text}")
                btn.setObjectName("navButton")
                btn.setProperty("active", "false")
                btn.setCursor(Qt.CursorShape.PointingHandCursor)
                btn.setFixedHeight(34)
                btn.clicked.connect(lambda _checked=False, k=key: self.goto(k))
                cl.addWidget(btn)
                self.nav_buttons[key] = btn
            nav_layout.addWidget(container)
            self.nav_group_children[group_title] = container
        nav_layout.addStretch(1)
        nav_scroll.setWidget(nav_inner)
        layout.addWidget(nav_scroll, 1)
        self._update_nav_group_visibility()

        card = QFrame()
        card.setObjectName("sidebarCard")
        card_layout = QVBoxLayout(card)
        card_layout.setContentsMargins(14, 12, 14, 12)
        card_layout.setSpacing(5)
        self.sidebar_res_label = label(f"应用 v{runtime.APP_VERSION} · 随包资源", "sidebarCardLabel")
        card_layout.addWidget(self.sidebar_res_label)
        version_text = f"main@{self.meta.get('upstream_commit_short', 'unknown')}"
        self.sidebar_version_label = label(version_text, "sidebarCardValue")
        card_layout.addWidget(self.sidebar_version_label)
        sd_pack = str(self.meta.get("sd_pack_commit", "")).split(" · ")[-1] if self.meta.get("sd_pack_commit") else ""
        meta_lines = (
            f"资源同步  {sd_pack}\n"
            f"{self.meta.get('payload_files', 0)} 个文件 · {fmt_size(self.meta.get('payload_total_bytes', 0))}"
        )
        self.sidebar_meta_label = label(meta_lines, "sidebarCardMeta", wrap=True)
        card_layout.addWidget(self.sidebar_meta_label)
        layout.addWidget(card)

        site_link = QPushButton("官网 / 下载新版  ↗")
        site_link.setObjectName("sidebarLink")
        site_link.setCursor(Qt.CursorShape.PointingHandCursor)
        site_link.clicked.connect(lambda: self._open_url(runtime.WEBSITE_URL))
        layout.addWidget(site_link)
        self.app_update_btn = QPushButton("检查软件更新")
        self.app_update_btn.setObjectName("sidebarLink")
        self.app_update_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.app_update_btn.clicked.connect(self._on_app_update_clicked)
        layout.addWidget(self.app_update_btn)
        link = QPushButton("上游开源项目  ↗")
        link.setObjectName("sidebarLink")
        link.setCursor(Qt.CursorShape.PointingHandCursor)
        link.clicked.connect(lambda: self._open_url(runtime.REPO_URL))
        layout.addWidget(link)
        offline = QLabel("离线可用 · 不联网即可完成全部写入")
        offline.setStyleSheet("color:#6B86A8;font-size:11px;padding-left:4px;")
        offline.setWordWrap(True)
        layout.addWidget(offline)
        return side

    def _toggle_nav_group(self, group_title: str) -> None:
        self.nav_expanded[group_title] = not self.nav_expanded.get(group_title, False)
        self._update_nav_group_visibility()

    def _update_nav_group_visibility(self) -> None:
        for group_title, _num, _children in NAV_TREE:
            expanded = bool(self.nav_expanded.get(group_title))
            container = self.nav_group_children.get(group_title)
            if container is not None:
                container.setVisible(expanded)
            btn = self.nav_group_buttons.get(group_title)
            if btn is not None:
                btn.setText(f"{_num}  {'▾' if expanded else '▸'}  {group_title}")

    def _new_page(self) -> tuple[QScrollArea, QVBoxLayout]:
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.Shape.NoFrame)
        scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        inner = QWidget()
        inner.setObjectName("pageRoot")
        layout = QVBoxLayout(inner)
        layout.setContentsMargins(30, 24, 30, 28)
        layout.setSpacing(14)
        scroll.setWidget(inner)
        return scroll, layout

    def _header(self, title: str, subtitle: str, right_widget: QWidget | None = None) -> QWidget:
        wrap = QWidget()
        row = QHBoxLayout(wrap)
        row.setContentsMargins(0, 0, 0, 2)
        row.setSpacing(14)
        accent = QFrame()
        accent.setObjectName("headerAccent")
        accent.setFixedSize(4, 42)
        row.addWidget(accent, 0, Qt.AlignmentFlag.AlignVCenter)
        col = QVBoxLayout()
        col.setContentsMargins(0, 0, 0, 0)
        col.setSpacing(3)
        col.addWidget(label(title, "pageTitle"))
        col.addWidget(label(subtitle, "pageSubtitle", wrap=True))
        row.addLayout(col, 1)
        if right_widget is not None:
            row.addWidget(right_widget, 0, Qt.AlignmentFlag.AlignTop)
        return wrap

    # ----------------------------------------------------------------- HOME
    def _build_home_page(self) -> QWidget:
        scroll, layout = self._new_page()
        status = Pill("SD 卡功能无需管理员", "info")
        self.home_status_pill = status
        layout.addWidget(self._header(
            "一键固化",
            "Sony ILCE-7RM3 · 固件 v3.10 · 把拓展菜单稳定放进存储卡",
            status,
        ))

        hero = QFrame()
        hero.setObjectName("hero")
        hero_layout = QHBoxLayout(hero)
        hero_layout.setContentsMargins(24, 20, 24, 20)
        hero_layout.setSpacing(20)
        left = QVBoxLayout()
        left.setContentsMargins(0, 0, 0, 0)
        left.setSpacing(7)
        left.addWidget(label("SONY ILCE-7RM3  ·  SD CARD WORKFLOW", "heroTag"))
        left.addWidget(label("一张卡，装好拓展菜单", "heroTitle", wrap=True))
        hero_text = label(
            "把最新 SD 资源包写入存储卡，升级时自动备份、逐文件校验；相机内的加载器只需安装一次，"
            "之后每次开机从相机菜单加载，不用再连电脑。",
            "heroText", wrap=True,
        )
        left.addWidget(hero_text)
        left.addWidget(label("注意：不是开机自动运行 —— 每次断电重启后需在相机菜单点一次「一键注入」。", "heroNote", wrap=True))
        hero_layout.addLayout(left, 1)

        stat = QFrame()
        stat.setObjectName("heroStat")
        stat.setFixedWidth(208)
        sl = QVBoxLayout(stat)
        sl.setContentsMargins(16, 13, 16, 13)
        sl.setSpacing(3)
        sl.addWidget(label("随包资源包", "heroStatLabel"))
        sl.addWidget(label(f"{self.meta.get('payload_files', 0)} 个文件", "heroStatValue"))
        sl.addWidget(label(f"{fmt_size(self.meta.get('payload_total_bytes', 0))} · SHA-256 校验", "heroStatLabel", wrap=True))
        sl.addWidget(label("仅上游内置资源 · 不含私有 LUT", "heroStatLabel", wrap=True))
        hero_layout.addWidget(stat, 0, Qt.AlignmentFlag.AlignVCenter)
        layout.addWidget(hero)

        steps_row = QHBoxLayout()
        steps_row.setContentsMargins(0, 0, 0, 0)
        steps_row.setSpacing(12)
        self.step_sd = StepCard(1, "写入 SD 卡", "先备份将被替换的文件，再原子写入并校验。照片、配置和自定义内容保持不动。")
        self.step_camera = StepCard(2, "安装相机入口", "仅首次或升级加载器时做一次。写入相机 /etc，自动备份并做 RAM 自检。")
        self.step_trigger = StepCard(3, "冷启动后触发", "彻底冷重启 → 设置第 7 页点「一键注入」→ 看到 EXT LOADED 后进入第 7 大类。")
        for card in (self.step_sd, self.step_camera, self.step_trigger):
            steps_row.addWidget(card, 1)
        layout.addLayout(steps_row)

        drive_card = Card()
        title_row = QHBoxLayout()
        title_row.setContentsMargins(0, 0, 0, 0)
        title_row.setSpacing(8)
        title_col = QVBoxLayout()
        title_col.setContentsMargins(0, 0, 0, 0)
        title_col.setSpacing(2)
        title_col.addWidget(label("选择存储卡", "sectionTitle"))
        title_col.addWidget(label("插好读卡器和相机存储卡，然后选择对应的盘符。不会自动写入任何盘。", "sectionSub", wrap=True))
        title_row.addLayout(title_col, 1)
        refresh_btn = QPushButton("刷新磁盘")
        refresh_btn.setObjectName("secondaryButton")
        refresh_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        refresh_btn.clicked.connect(lambda: self.refresh_drives(auto_select=False))
        title_row.addWidget(refresh_btn, 0, Qt.AlignmentFlag.AlignTop)
        drive_card.body.addLayout(title_row)

        content_row = QHBoxLayout()
        content_row.setContentsMargins(0, 2, 0, 0)
        content_row.setSpacing(16)

        left_col = QVBoxLayout()
        left_col.setContentsMargins(0, 0, 0, 0)
        left_col.setSpacing(8)
        self.drive_list_widget = QWidget()
        self.drive_list_layout = QVBoxLayout(self.drive_list_widget)
        self.drive_list_layout.setContentsMargins(0, 0, 0, 0)
        self.drive_list_layout.setSpacing(8)
        left_col.addWidget(self.drive_list_widget)
        self.show_all_cb = QCheckBox("显示本地磁盘 / 读卡器（部分读卡器会这样显示；需在写入前再次确认）")
        self.show_all_cb.toggled.connect(self._on_show_all_toggled)
        left_col.addWidget(self.show_all_cb)
        self.drive_hint = label("", "tiny", wrap=True)
        left_col.addWidget(self.drive_hint)
        left_col.addStretch(1)
        content_row.addLayout(left_col, 1)

        preview = QFrame()
        preview.setObjectName("softCard")
        preview.setFixedWidth(300)
        pv = QVBoxLayout(preview)
        pv.setContentsMargins(16, 14, 16, 14)
        pv.setSpacing(7)
        pv.addWidget(label("写入预览", "sectionTitle"))
        self.preview_target = label("尚未选择存储卡", "valueLabel", wrap=True)
        pv.addWidget(self.preview_target)
        self.preview_summary = label("选择左侧存储卡后，这里会显示本次写入清单。", "sectionSub", wrap=True)
        pv.addWidget(self.preview_summary)
        self.preview_details = label("", "muted", wrap=True)
        pv.addWidget(self.preview_details)
        self.preview_error = label("", "dialogError", wrap=True)
        self.preview_error.hide()
        pv.addWidget(self.preview_error)
        self.sd_progress = InlineProgress()
        pv.addWidget(self.sd_progress)
        self.sd_result_banner = Banner("success", "", "")
        self.sd_result_banner.hide()
        pv.addWidget(self.sd_result_banner)
        self.sd_install_btn = QPushButton("选择存储卡后继续")
        self.sd_install_btn.setObjectName("primaryButton")
        self.sd_install_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.sd_install_btn.setEnabled(False)
        self.sd_install_btn.clicked.connect(self.confirm_and_install_sd)
        pv.addWidget(self.sd_install_btn)
        self.sd_next_btn = QPushButton("下一步：安装相机入口  →")
        self.sd_next_btn.setObjectName("secondaryButton")
        self.sd_next_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.sd_next_btn.clicked.connect(lambda: self.goto("camera"))
        self.sd_next_btn.hide()
        pv.addWidget(self.sd_next_btn)
        pv.addWidget(label("只管理 A7R3EXT/ 与随包 LUT；不格式化，不删除照片、用户 LUT、CONFIG.CFG、音效或 GYRO 数据。", "tiny", wrap=True))
        content_row.addWidget(preview, 0)
        drive_card.body.addLayout(content_row)
        layout.addWidget(drive_card)

        layout.addWidget(Banner(
            "info", "每次开机后的正确动作",
            "按 MENU → 设置 → 第 7 页 → 点击「一键注入」。只有安装固化入口后，原「认证标识」才会显示为「一键注入」；"
            "插件本体始终只存在于内存，断电后需要再次触发加载。",
        ))
        layout.addStretch(1)
        return scroll

    # ------------------------------------------------------------ RESOURCES
    # ------------------------------------------------------------------ LUT
    def _build_lut_page(self) -> QWidget:
        scroll, layout = self._new_page()
        status = Pill("在线浏览 · 本地转换", "info")
        self.lut_status_pill = status
        layout.addWidget(self._header(
            "LUT 工坊",
            "像逛 LUT 商店一样搜索、筛选、下载；或拖入本地 .cube 一键转换并写入存储卡",
            status,
        ))
        self.lut_tabs = QTabWidget()
        self.lut_tabs.setDocumentMode(True)
        self.lut_tabs.setStyleSheet(
            "QTabWidget::pane { border: 0; }"
            "QTabBar::tab { background: #EEF4FB; color: #43546B; padding: 9px 22px; "
            "border-radius: 9px; margin-right: 6px; font-weight: 600; }"
            "QTabBar::tab:selected { background: #1761BF; color: #FFFFFF; }"
            "QTabBar::tab:hover:!selected { background: #E2ECF8; }"
        )
        self.lut_online_tab = self._build_lut_online_tab()
        self.lut_local_tab = self._build_lut_local_tab()
        self.lut_tabs.addTab(self.lut_online_tab, "在线浏览 LUT")
        self.lut_tabs.addTab(self.lut_local_tab, "转换 / 写入存储卡")
        self.lut_tabs.currentChanged.connect(self._on_lut_tab_changed)
        layout.addWidget(self.lut_tabs)
        layout.addStretch(1)
        self.refresh_lut_targets()
        self._refresh_lut_queue_ui()
        self._update_lut_buttons()
        return scroll

    def _build_lut_online_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(0, 12, 0, 0)
        layout.setSpacing(14)
        self.lut_page = 1
        self.lut_page_size = 60  # 3 columns x 20 rows per page
        self.lut_page_total = 1
        self.lut_filtered_packs: list[dict[str, Any]] = []

        repo_card = Card()
        head_row = QHBoxLayout()
        head_row.setContentsMargins(0, 0, 0, 0)
        head_row.setSpacing(8)
        head_row.addWidget(label("LUT 仓库", "sectionTitle"))
        head_row.addStretch(1)
        self.lut_repo_settings_btn = QPushButton("仓库设置")
        self.lut_repo_settings_btn.setObjectName("linkButton")
        self.lut_repo_settings_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_repo_settings_btn.clicked.connect(self._toggle_lut_repo_settings)
        self.lut_repo_check_btn = QPushButton("刷新")
        self.lut_repo_check_btn.setObjectName("linkButton")
        self.lut_repo_check_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_repo_check_btn.clicked.connect(self._check_lut_repo)
        self.lut_repo_upload_btn = QPushButton("上传 LUT ↗")
        self.lut_repo_upload_btn.setObjectName("secondaryButton")
        self.lut_repo_upload_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_repo_upload_btn.clicked.connect(lambda: self._open_url(runtime.LUT_REPO_UPLOAD_URL))
        head_row.addWidget(self.lut_repo_settings_btn)
        head_row.addWidget(self.lut_repo_check_btn)
        head_row.addWidget(self.lut_repo_upload_btn)
        repo_card.body.addLayout(head_row)
        self.lut_repo_status = label("正在连接 LUT 仓库…", "sectionSub", wrap=True)
        repo_card.body.addWidget(self.lut_repo_status)
        repo_card.body.addWidget(label(
            "使用步骤：① 直接搜索或按色彩空间/标签筛选 → ② 点「下载并写入…」→ "
            "③ 自动跳到「转换 / 写入存储卡」，选择目标存储卡后点「一键开始」。",
            "sectionSub", wrap=True,
        ))
        # Small collapsible custom-repository settings. The built-in endpoint is
        # never shown in the normal UI; users only see it here if they open settings.
        self.lut_repo_settings_panel = QFrame()
        self.lut_repo_settings_panel.setObjectName("neutralPanel")
        sp = QVBoxLayout(self.lut_repo_settings_panel)
        sp.setContentsMargins(12, 10, 12, 10)
        sp.setSpacing(6)
        sp.addWidget(label("自定义 LUT 仓库（留空则使用内置仓库）", "panelTitle", wrap=True))
        self.lut_repo_url_edit = QLineEdit()
        self.lut_repo_url_edit.setPlaceholderText("填写其他 LUT 仓库根地址；留空使用内置仓库")
        self.lut_repo_url_edit.setText(self.lut_repo_custom_url)
        self.lut_repo_url_edit.returnPressed.connect(self._save_lut_repo_url)
        sp.addWidget(self.lut_repo_url_edit)
        sp_row = QHBoxLayout()
        sp_row.setContentsMargins(0, 0, 0, 0)
        sp_row.setSpacing(8)
        save_btn = QPushButton("保存并连接")
        save_btn.setObjectName("secondaryButton")
        save_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        save_btn.clicked.connect(self._save_lut_repo_url)
        reset_btn = QPushButton("恢复内置仓库")
        reset_btn.setObjectName("secondaryButton")
        reset_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        reset_btn.clicked.connect(self._reset_lut_repo_url)
        sp_row.addWidget(save_btn)
        sp_row.addWidget(reset_btn)
        sp_row.addStretch(1)
        sp.addLayout(sp_row)
        self.lut_repo_settings_panel.hide()
        repo_card.body.addWidget(self.lut_repo_settings_panel)
        layout.addWidget(repo_card)

        filter_card = Card()
        filter_card.body.addWidget(label("搜索与筛选", "sectionTitle"))
        row2 = QHBoxLayout()
        row2.setContentsMargins(0, 0, 0, 0)
        row2.setSpacing(8)
        self.lut_search_edit = QLineEdit()
        self.lut_search_edit.setPlaceholderText("搜索 LUT 名称、作者、标签、描述…")
        self.lut_search_edit.returnPressed.connect(self._lut_search_online)
        self.lut_search_btn = QPushButton("搜索")
        self.lut_search_btn.setObjectName("secondaryButton")
        self.lut_search_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_search_btn.clicked.connect(self._lut_search_online)
        row2.addWidget(self.lut_search_edit, 1)
        row2.addWidget(self.lut_search_btn)
        filter_card.body.addLayout(row2)
        row3 = QHBoxLayout()
        row3.setContentsMargins(0, 0, 0, 0)
        row3.setSpacing(8)
        self.lut_source_filter = QComboBox()
        self.lut_source_filter.addItem("全部色彩空间", "")
        for key in ("std", "slog2", "slog3", "hlg"):
            self.lut_source_filter.addItem(key, key)
        self.lut_source_filter.currentIndexChanged.connect(self._apply_lut_filters)
        self.lut_tag_filter = QComboBox()
        self.lut_tag_filter.addItem("全部标签", "")
        self.lut_tag_filter.currentIndexChanged.connect(self._apply_lut_filters)
        self.lut_sort_combo = QComboBox()
        self.lut_sort_combo.addItem("排序：最新上传", "latest")
        self.lut_sort_combo.addItem("排序：名称 A-Z", "name")
        self.lut_sort_combo.addItem("排序：风格数最多", "looks")
        self.lut_sort_combo.addItem("排序：下载最多", "popular")
        self.lut_sort_combo.currentIndexChanged.connect(self._apply_lut_filters)
        row3.addWidget(label("色彩空间", "sectionSub"))
        row3.addWidget(self.lut_source_filter)
        row3.addWidget(label("标签", "sectionSub"))
        row3.addWidget(self.lut_tag_filter)
        row3.addStretch(1)
        row3.addWidget(self.lut_sort_combo)
        filter_card.body.addLayout(row3)
        self.lut_repo_summary = label("连接仓库后显示 LUT 列表", "sectionSub", wrap=True)
        filter_card.body.addWidget(self.lut_repo_summary)
        layout.addWidget(filter_card)

        pager_row = QHBoxLayout()
        pager_row.setContentsMargins(0, 0, 0, 0)
        pager_row.setSpacing(10)
        self.lut_prev_page_btn = QPushButton("上一页")
        self.lut_prev_page_btn.setObjectName("secondaryButton")
        self.lut_prev_page_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_prev_page_btn.clicked.connect(lambda: self._change_lut_page(-1))
        self.lut_page_label = label("第 1 / 1 页", "sectionSub")
        self.lut_next_page_btn = QPushButton("下一页")
        self.lut_next_page_btn.setObjectName("secondaryButton")
        self.lut_next_page_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_next_page_btn.clicked.connect(lambda: self._change_lut_page(1))
        pager_row.addStretch(1)
        pager_row.addWidget(self.lut_prev_page_btn)
        pager_row.addWidget(self.lut_page_label)
        pager_row.addWidget(self.lut_next_page_btn)
        pager_row.addStretch(1)
        self.lut_pager_widget = QWidget()
        self.lut_pager_widget.setLayout(pager_row)
        self.lut_pager_widget.hide()
        layout.addWidget(self.lut_pager_widget)

        self.lut_cards_widget = QWidget()
        self.lut_cards_grid = QGridLayout(self.lut_cards_widget)
        self.lut_cards_grid.setContentsMargins(0, 0, 0, 0)
        self.lut_cards_grid.setHorizontalSpacing(12)
        self.lut_cards_grid.setVerticalSpacing(12)
        layout.addWidget(self.lut_cards_widget)
        self.lut_cards_empty = label(
            "还没有 LUT。先在上方填写仓库地址并点「连接仓库」，或切到「转换 / 写入存储卡」拖入本地 .cube。",
            "sectionSub", wrap=True, alignment=Qt.AlignmentFlag.AlignCenter,
        )
        self.lut_cards_empty.setMinimumHeight(160)
        layout.addWidget(self.lut_cards_empty)
        self.lut_cards_widget.hide()
        layout.addStretch(1)
        return page

    def _build_lut_local_tab(self) -> QWidget:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(0, 12, 0, 0)
        layout.setSpacing(14)

        target_card = Card()
        target_card.body.addWidget(label("1. 选择目标存储卡", "sectionTitle"))
        row = QHBoxLayout()
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(8)
        self.lut_target_combo = QComboBox()
        self.lut_target_combo.setMinimumWidth(420)
        self.lut_target_combo.currentIndexChanged.connect(self._on_lut_target_changed)
        refresh_btn = QPushButton("刷新存储卡")
        refresh_btn.setObjectName("secondaryButton")
        refresh_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        refresh_btn.clicked.connect(self.refresh_lut_targets)
        row.addWidget(self.lut_target_combo, 1)
        row.addWidget(refresh_btn)
        target_card.body.addLayout(row)
        self.lut_target_hint = label("请选择要写入的存储卡；只会在 LUT/ 下写入/更新 custom-cubes.zplook。", "sectionSub", wrap=True)
        target_card.body.addWidget(self.lut_target_hint)
        layout.addWidget(target_card)

        drop_card = Card()
        drop_card.body.addWidget(label("2. 拖入 .cube，或使用从在线仓库下载的包", "sectionTitle"))
        self.lut_drop_area = LutDropArea()
        self.lut_drop_area.filesDropped.connect(self._on_lut_drop_paths)
        self.lut_drop_area.clicked.connect(self._choose_lut_files)
        drop_card.body.addWidget(self.lut_drop_area)
        row2 = QHBoxLayout()
        row2.setContentsMargins(0, 0, 0, 0)
        row2.setSpacing(8)
        self.lut_add_btn = QPushButton("选择 .cube 文件")
        self.lut_add_btn.setObjectName("secondaryButton")
        self.lut_add_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_add_btn.clicked.connect(self._choose_lut_files)
        self.lut_clear_btn = QPushButton("清空队列")
        self.lut_clear_btn.setObjectName("secondaryButton")
        self.lut_clear_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_clear_btn.clicked.connect(self._clear_lut_queue)
        self.lut_source_combo = QComboBox()
        self.lut_source_combo.addItem("自动检测（按文件名/子目录）", "auto")
        self.lut_source_combo.addItem("标准 std（PP 关闭）", "std")
        self.lut_source_combo.addItem("S-Log2", "slog2")
        self.lut_source_combo.addItem("S-Log3", "slog3")
        self.lut_source_combo.addItem("HLG", "hlg")
        self.lut_source_combo.currentIndexChanged.connect(self._refresh_lut_queue_ui)
        row2.addWidget(self.lut_add_btn)
        row2.addWidget(self.lut_clear_btn)
        row2.addStretch(1)
        row2.addWidget(label("源色彩空间：", "sectionSub"))
        row2.addWidget(self.lut_source_combo)
        drop_card.body.addLayout(row2)
        self.lut_files_info = label("尚未选择 LUT 文件", "sectionSub", wrap=True)
        drop_card.body.addWidget(self.lut_files_info)
        self.lut_prebuilt_label = label("", "sectionSub", wrap=True)
        self.lut_prebuilt_label.hide()
        drop_card.body.addWidget(self.lut_prebuilt_label)
        self.lut_files_table = QTableWidget(0, 3)
        self.lut_files_table.setHorizontalHeaderLabels(["文件名", "源色彩空间", "大小"])
        self.lut_files_table.verticalHeader().setVisible(False)
        self.lut_files_table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.lut_files_table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        self.lut_files_table.horizontalHeader().setStretchLastSection(True)
        self.lut_files_table.setColumnWidth(0, 360)
        self.lut_files_table.setColumnWidth(1, 170)
        self.lut_files_table.setMinimumHeight(150)
        self.lut_files_table.setMaximumHeight(220)
        drop_card.body.addWidget(self.lut_files_table)
        layout.addWidget(drop_card)

        action_card = Card()
        action_card.body.addWidget(label("3. 一键开始", "sectionTitle"))
        action_card.body.addWidget(label(
            "转换成功后自动写入存储卡的 LUT/custom-cubes.zplook；原文件会先备份，可在「备份与回滚」页撤销。"
            "不会改照片、视频、A7R3EXT/ 配置或其他 LUT。",
            "sectionSub", wrap=True,
        ))
        self.lut_progress = InlineProgress()
        action_card.body.addWidget(self.lut_progress)
        self.lut_start_btn = QPushButton("一键开始：转换并写入存储卡")
        self.lut_start_btn.setObjectName("primaryButton")
        self.lut_start_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.lut_start_btn.setMinimumHeight(42)
        self.lut_start_btn.clicked.connect(self.start_lut_workflow)
        action_card.body.addWidget(self.lut_start_btn)
        self.lut_result_label = label("等待开始…", "sectionSub", wrap=True)
        action_card.body.addWidget(self.lut_result_label)
        self.lut_log = LogBox(min_height=150)
        action_card.body.addWidget(self.lut_log)
        layout.addWidget(action_card)

        tools_card = Card()
        tools_card.body.addWidget(label("上游桌面端 LUT 工具（批量 / 单文件 / 文件夹）", "sectionTitle"))
        tools_card.body.addWidget(label(
            "扫描 worker 的 lut_cubes/ 并按子目录/文件名识别源空间；可整包生成 custom-cubes.zplook、重新生成内置 Log/HLG 还原包，"
            "也可转换单个 .cube 或整个文件夹。生成文件位于 worker 根下的 build/，可复制到 SD 卡 /LUT/ 使用。",
            "sectionSub", wrap=True))
        trow = QHBoxLayout()
        trow.setContentsMargins(0, 0, 0, 0)
        trow.setSpacing(8)
        for text, slot in (
            ("扫描 lut_cubes/", self._lut_tool_scan),
            ("打包全部生成 custom-cubes.zplook", self._lut_tool_batch),
            ("重新生成内置 Log/HLG 还原包", self._lut_tool_builtin),
        ):
            b = QPushButton(text)
            b.setObjectName("secondaryButton")
            b.setCursor(Qt.CursorShape.PointingHandCursor)
            b.clicked.connect(slot)
            trow.addWidget(b)
        trow.addStretch(1)
        tools_card.body.addLayout(trow)
        self.lut_tools_scan_label = label("尚未扫描 lut_cubes/。", "sectionSub", wrap=True)
        tools_card.body.addWidget(self.lut_tools_scan_label)

        single_row = QHBoxLayout()
        single_row.setContentsMargins(0, 0, 0, 0)
        single_row.setSpacing(8)
        self.lut_single_edit = QLineEdit()
        self.lut_single_edit.setReadOnly(True)
        self.lut_single_edit.setPlaceholderText("尚未选择单个 .cube")
        single_row.addWidget(self.lut_single_edit, 1)
        sb = QPushButton("选择 .cube")
        sb.setObjectName("secondaryButton")
        sb.clicked.connect(self._lut_tool_pick_file)
        single_row.addWidget(sb)
        self.lut_tool_source_combo = QComboBox()
        self.lut_tool_source_combo.addItem("自动", "auto")
        self.lut_tool_source_combo.addItem("std", "std")
        self.lut_tool_source_combo.addItem("slog2", "slog2")
        self.lut_tool_source_combo.addItem("slog3", "slog3")
        self.lut_tool_source_combo.addItem("hlg", "hlg")
        single_row.addWidget(self.lut_tool_source_combo)
        self.lut_tool_name_edit = QLineEdit()
        self.lut_tool_name_edit.setPlaceholderText("显示名称（可选）")
        self.lut_tool_name_edit.setMaximumWidth(190)
        single_row.addWidget(self.lut_tool_name_edit)
        ct = QPushButton("转换这个 .cube")
        ct.setObjectName("primaryButton")
        ct.clicked.connect(self._lut_tool_single)
        single_row.addWidget(ct)
        tools_card.body.addLayout(single_row)

        dir_row = QHBoxLayout()
        dir_row.setContentsMargins(0, 0, 0, 0)
        dir_row.setSpacing(8)
        self.lut_dir_edit = QLineEdit()
        self.lut_dir_edit.setReadOnly(True)
        self.lut_dir_edit.setPlaceholderText("尚未选择 LUT 文件夹")
        dir_row.addWidget(self.lut_dir_edit, 1)
        db = QPushButton("选择文件夹")
        db.setObjectName("secondaryButton")
        db.clicked.connect(self._lut_tool_pick_dir)
        dir_row.addWidget(db)
        cb = QPushButton("打包这个文件夹")
        cb.setObjectName("secondaryButton")
        cb.clicked.connect(self._lut_tool_dir)
        dir_row.addWidget(cb)
        tools_card.body.addLayout(dir_row)
        self.lut_tools_result_label = label("等待操作…", "sectionSub", wrap=True)
        tools_card.body.addWidget(self.lut_tools_result_label)
        self.lut_tools_log = LogBox(min_height=130)
        tools_card.body.addWidget(self.lut_tools_log)
        layout.addWidget(tools_card)
        return page

    def _lut_tool_scan(self) -> None:
        def done(result: dict) -> None:
            cubes = result.get("cubes") or []
            self.lut_tools_scan_label.setText(
                f"扫描目录：{result.get('dir')} · 找到 {result.get('count', len(cubes))} 个 .cube"
                + (" · numpy 可用" if result.get("numpy_available") else " · 未检测到 numpy"))
            for c in cubes[:100]:
                self._sidecar_log(self.lut_tools_log, f"[{c.get('source', 'std')}] {c.get('relative')} · {fmt_size(int(c.get('size') or 0))}")
            if len(cubes) > 100:
                self._sidecar_log(self.lut_tools_log, f"[提示] 仅列出前 100 个，共 {len(cubes)} 个。")
        self._start_sidecar("lut_scan", {}, log_box=self.lut_tools_log, on_done=done,
                            on_failed=lambda m: self.lut_tools_result_label.setText("扫描失败：" + m))

    def _lut_tool_convert(self, mode: str, extra: dict[str, Any] | None = None) -> None:
        params = {"mode": mode, **(extra or {})}
        self.lut_tools_result_label.setText(f"正在执行 {mode} 转换…（请查看日志）")
        def done(result: dict) -> None:
            path = result.get("output_path")
            self.lut_tools_result_label.setText(
                f"完成：{path}" + (f"（{fmt_size(int(result.get('output_size') or 0))}）" if result.get("output_size") else ""))
        def bad(message: str) -> None:
            self.lut_tools_result_label.setText("转换失败：" + message)
        self._start_sidecar("lut_convert", params, log_box=self.lut_tools_log, on_done=done, on_failed=bad,
                            timeout_ms=60 * 60 * 1000)

    def _lut_tool_batch(self) -> None:
        self._lut_tool_convert("batch")

    def _lut_tool_builtin(self) -> None:
        self._lut_tool_convert("builtin")

    def _lut_tool_pick_file(self) -> None:
        path, _ = QFileDialog.getOpenFileName(self, "选择 .cube 文件", "", "Cube LUT (*.cube);;所有文件 (*)")
        if path:
            self.lut_single_edit.setText(path)

    def _lut_tool_pick_dir(self) -> None:
        path = QFileDialog.getExistingDirectory(self, "选择 LUT 文件夹")
        if path:
            self.lut_dir_edit.setText(path)

    def _lut_tool_single(self) -> None:
        path = self.lut_single_edit.text().strip()
        if not path:
            self.lut_tools_result_label.setText("请先选择单个 .cube。")
            return
        extra = {"cube_path": path, "source": str(self.lut_tool_source_combo.currentData() or "auto")}
        name = self.lut_tool_name_edit.text().strip()
        if name:
            extra["name"] = name
        self._lut_tool_convert("single", extra)

    def _lut_tool_dir(self) -> None:
        path = self.lut_dir_edit.text().strip()
        if not path:
            self.lut_tools_result_label.setText("请先选择 LUT 文件夹。")
            return
        self._lut_tool_convert("dir", {"dir": path})

    def _on_lut_tab_changed(self, index: int) -> None:
        if index == 0:
            if (not self.test_mode and not self.lut_repo_packs
                    and not self.lut_repo_busy and not self.lut_busy):
                self._check_lut_repo()
        else:
            self.refresh_lut_targets()

    def _lut_search_online(self, *_args) -> None:
        self._check_lut_repo()

    def _effective_lut_repo_url(self) -> str:
        custom = (self.lut_repo_custom_url or "").strip()
        if custom:
            return custom
        env_url = os.environ.get("A7R3_LUT_REPO_URL", "").strip()
        if env_url:
            return env_url
        return runtime.DEFAULT_LUT_REPO_URL

    def _toggle_lut_repo_settings(self, *_args) -> None:
        if not hasattr(self, "lut_repo_settings_panel"):
            return
        visible = self.lut_repo_settings_panel.isVisible()
        self.lut_repo_settings_panel.setVisible(not visible)

    def _save_lut_repo_url(self, *_args) -> None:
        url = self.lut_repo_url_edit.text().strip()
        if url:
            try:
                lut_repo.LutRepositoryClient(url)
            except Exception as exc:
                self.lut_repo_status.setText(f"仓库地址无效：{exc}")
                return
            self.lut_repo_custom_url = url
            self.settings.setValue("lutRepoUrl", url)
        else:
            self.lut_repo_custom_url = ""
            self.settings.remove("lutRepoUrl")
        self.settings.sync()
        self.lut_repo_client = None
        self.lut_repo_packs = []
        self.lut_repo_status.setText("正在连接仓库…")
        self._apply_lut_filters()
        self._check_lut_repo()

    def _reset_lut_repo_url(self, *_args) -> None:
        self.lut_repo_url_edit.clear()
        self.lut_repo_custom_url = ""
        self.settings.remove("lutRepoUrl")
        self.settings.sync()
        self.lut_repo_client = None
        self.lut_repo_packs = []
        self.lut_repo_status.setText("已恢复内置 LUT 仓库，正在连接…")
        self._apply_lut_filters()
        self._check_lut_repo()

    def _clear_lut_cards(self) -> None:
        if not hasattr(self, "lut_cards_grid"):
            return
        while self.lut_cards_grid.count():
            item = self.lut_cards_grid.takeAt(0)
            widget = item.widget()
            if widget is not None:
                # Hide/detach immediately so old cards from a previous page,
                # sort or filter cannot linger under the newly added cards
                # while deleteLater() is still waiting for the event loop.
                widget.hide()
                widget.setParent(None)
                widget.deleteLater()

    def _make_lut_card(self, pack: dict[str, Any]) -> QFrame:
        card = Card(object_name="lutCard", margins=(16, 14, 16, 14), spacing=7)
        card.setMinimumWidth(250)
        card.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Preferred)
        title = label(str(pack.get("name") or "未命名 LUT"), "panelTitle", wrap=True)
        card.body.addWidget(title)
        author = str(pack.get("author") or "匿名作者")
        card.body.addWidget(label(f"作者：{author}", "sectionSub", wrap=True))
        badges = QHBoxLayout()
        badges.setContentsMargins(0, 0, 0, 0)
        badges.setSpacing(6)
        source = str(pack.get("source") or "std")
        badges.addWidget(Pill(source.upper(), "info"))
        fmt = str(pack.get("format") or "zplook")
        badges.addWidget(Pill("ZPLOOK" if fmt == "zplook" else "CUBE", "success" if fmt == "zplook" else "warning"))
        looks = pack.get("looks_count")
        if looks:
            badges.addWidget(label(f"{looks} 个风格", "sectionSub"))
        downloads = int(pack.get("download_count") or 0)
        badges.addWidget(label(f"下载 {downloads}", "sectionSub"))
        badges.addStretch(1)
        card.body.addLayout(badges)
        desc = str(pack.get("description") or "暂无描述")
        if len(desc) > 120:
            desc = desc[:119] + "…"
        card.body.addWidget(label(desc, "sectionSub", wrap=True))
        tags = [str(t) for t in (pack.get("tags") or []) if str(t).strip()]
        if tags:
            card.body.addWidget(label("标签：" + " · ".join(tags[:6]), "sectionSub", wrap=True))
        card.body.addStretch(1)
        btn = QPushButton("下载并写入…")
        btn.setObjectName("primaryButton")
        btn.setCursor(Qt.CursorShape.PointingHandCursor)
        btn.clicked.connect(lambda _checked=False, p=pack: self._download_lut_pack(p))
        card.body.addWidget(btn)
        return card

    def _apply_lut_filters(self, *_args, reset_page: bool = True) -> None:
        if not hasattr(self, "lut_repo_summary"):
            return
        query = self.lut_search_edit.text().strip().lower()
        source = str(self.lut_source_filter.currentData() or "")
        tag = str(self.lut_tag_filter.currentData() or "")
        packs = list(self.lut_repo_packs)
        if query:
            def hay(p: dict[str, Any]) -> str:
                return " ".join([
                    str(p.get("name") or ""), str(p.get("author") or ""),
                    str(p.get("description") or ""), str(p.get("category") or ""),
                    " ".join(str(t) for t in (p.get("tags") or [])),
                ]).lower()
            packs = [p for p in packs if query in hay(p)]
        if source:
            packs = [p for p in packs if str(p.get("source") or "") == source]
        if tag:
            packs = [p for p in packs if tag in [str(t) for t in (p.get("tags") or [])]]
        sort = str(self.lut_sort_combo.currentData() or "latest") if hasattr(self, "lut_sort_combo") else "latest"
        if sort == "name":
            packs.sort(key=lambda p: str(p.get("name") or "").lower())
        elif sort == "looks":
            packs.sort(key=lambda p: int(p.get("looks_count") or 0), reverse=True)
        elif sort == "popular":
            packs.sort(
                key=lambda p: (int(p.get("download_count") or 0), str(p.get("updated_at") or "")),
                reverse=True,
            )
        else:
            packs.sort(key=lambda p: str(p.get("updated_at") or ""), reverse=True)
        page_size = max(1, int(getattr(self, "lut_page_size", 60) or 60))
        total_pages = max(1, (len(packs) + page_size - 1) // page_size)
        if reset_page or not hasattr(self, "lut_page"):
            self.lut_page = 1
        self.lut_page = max(1, min(int(getattr(self, "lut_page", 1) or 1), total_pages))
        self.lut_page_total = total_pages
        self.lut_filtered_packs = packs
        self._clear_lut_cards()
        if not packs:
            self.lut_repo_summary.setText(
                f"共 {len(self.lut_repo_packs)} 个 LUT 包"
                + (f"，当前筛选显示 0 个" if self.lut_repo_packs else "")
            )
            self.lut_cards_widget.hide()
            if hasattr(self, "lut_pager_widget"):
                self.lut_pager_widget.hide()
                self.lut_page_label.setText("第 1 / 1 页")
                self.lut_prev_page_btn.setEnabled(False)
                self.lut_next_page_btn.setEnabled(False)
            self.lut_cards_empty.setText(
                "没有符合条件的 LUT。请调整搜索词/筛选条件，或先连接仓库。"
                if self.lut_repo_packs else "仓库里还没有 LUT。"
            )
            self.lut_cards_empty.show()
            return
        start = (self.lut_page - 1) * page_size
        end = min(start + page_size, len(packs))
        summary = f"共 {len(self.lut_repo_packs)} 个 LUT 包"
        if len(packs) != len(self.lut_repo_packs):
            summary += f"，当前筛选显示 {len(packs)} 个"
        if total_pages > 1:
            summary += f" · 第 {self.lut_page}/{total_pages} 页（本页 {start + 1}–{end}）"
        self.lut_repo_summary.setText(summary)
        self.lut_cards_empty.hide()
        self.lut_cards_widget.show()
        cols = 3
        for i, pack in enumerate(packs[start:end]):
            self.lut_cards_grid.addWidget(self._make_lut_card(pack), i // cols, i % cols)
        if hasattr(self, "lut_pager_widget"):
            self.lut_pager_widget.setVisible(total_pages > 1)
            self.lut_page_label.setText(f"第 {self.lut_page} / {total_pages} 页")
            self.lut_prev_page_btn.setEnabled(self.lut_page > 1)
            self.lut_next_page_btn.setEnabled(self.lut_page < total_pages)

    def _change_lut_page(self, delta: int) -> None:
        if not hasattr(self, "lut_pager_widget") or not self.lut_filtered_packs:
            return
        page_size = max(1, int(getattr(self, "lut_page_size", 60) or 60))
        total_pages = max(1, (len(self.lut_filtered_packs) + page_size - 1) // page_size)
        current = int(getattr(self, "lut_page", 1) or 1)
        new_page = max(1, min(total_pages, current + int(delta)))
        if new_page == current:
            return
        self.lut_page = new_page
        self._apply_lut_filters(reset_page=False)

    def refresh_lut_targets(self) -> None:
        if not hasattr(self, "lut_target_combo"):
            return
        current = self.lut_target_root
        drives = []
        try:
            drives = self.manager.list_drives()
        except Exception as exc:
            self.lut_target_hint.setText(f"刷新存储卡失败：{exc}")
        self.lut_target_combo.blockSignals(True)
        self.lut_target_combo.clear()
        self.lut_target_combo.addItem("请选择存储卡…", None)
        for d in drives:
            root = d.get("root", "")
            try:
                free_gb = d.get("free_bytes", 0) / (1024 ** 3)
                label_text = f"{root} · {d.get('label') or ('可移动存储卡' if d.get('is_removable') else '本地磁盘')} · {free_gb:.1f} GB 可用"
            except Exception:
                label_text = f"{root} · {d.get('label', '')}"
            if d.get("test_mode"):
                label_text = f"{root} · 自动化测试目标（不会写入真实卡）"
            self.lut_target_combo.addItem(label_text, root)
        preferred = current or self.selected_root
        idx = self.lut_target_combo.findData(preferred) if preferred else -1
        if idx < 0 and len(drives) == 1:
            idx = 1
        self.lut_target_combo.setCurrentIndex(max(0, idx))
        self.lut_target_combo.blockSignals(False)
        self._on_lut_target_changed()

    def _on_lut_target_changed(self, *_args) -> None:
        if not hasattr(self, "lut_target_combo"):
            return
        self.lut_target_root = self.lut_target_combo.currentData()
        if self.lut_target_root:
            self.lut_target_hint.setText(f"目标：{self.lut_target_root} · 仅写入 LUT/custom-cubes.zplook（先备份旧文件）")
        else:
            self.lut_target_hint.setText("请选择要写入的存储卡；只会在 LUT/ 下写入/更新 custom-cubes.zplook。")
        self._update_lut_buttons()

    def _append_lut_log(self, line: str) -> None:
        if hasattr(self, "lut_log"):
            self.lut_log.append_line(line)
            try:
                self.activity_log.append_line(line)
            except Exception:
                pass

    def _on_lut_drop_paths(self, paths: list[str]) -> None:
        cubes, skipped = lut_tools.collect_cube_files(paths)
        if skipped:
            self._append_lut_log(f"[LUT] 已忽略 {len(skipped)} 个非 .cube 路径")
        if not cubes:
            self.lut_result_label.setText("没有发现 .cube 文件。请拖入 .cube 文件或包含 .cube 的文件夹。")
            self._append_lut_log("[LUT] 未发现 .cube 文件")
            return
        existing = {str(p).lower() for p in self.lut_files}
        added = 0
        for p in cubes:
            if str(p).lower() not in existing:
                self.lut_files.append(p)
                existing.add(str(p).lower())
                added += 1
        if added:
            self.lut_prebuilt_pack = None
            self._append_lut_log(f"[LUT] 已加入 {added} 个 .cube 文件（当前共 {len(self.lut_files)} 个）")
        self._refresh_lut_queue_ui()

    def _choose_lut_files(self) -> None:
        files, _ = QFileDialog.getOpenFileNames(self, "选择 .cube LUT 文件", "", "Cube LUT (*.cube);;所有文件 (*)")
        if files:
            self._on_lut_drop_paths(files)

    def _clear_lut_queue(self) -> None:
        if self.lut_busy:
            return
        self.lut_files = []
        self.lut_source_overrides = {}
        self.lut_prebuilt_pack = None
        self._append_lut_log("[LUT] 队列已清空")
        self._refresh_lut_queue_ui()

    def _refresh_lut_queue_ui(self) -> None:
        if not hasattr(self, "lut_files_table"):
            return
        table = self.lut_files_table
        table.setRowCount(0)
        override = self.lut_source_combo.currentData() if hasattr(self, "lut_source_combo") else "auto"
        for p in self.lut_files:
            row = table.rowCount()
            table.insertRow(row)
            source = override if override != "auto" else self.lut_source_overrides.get(str(p), lut_tools.detect_lut_source(p))
            table.setItem(row, 0, QTableWidgetItem(p.name))
            table.setItem(row, 1, QTableWidgetItem(lut_tools.SOURCE_LABELS.get(source, source)))
            table.setItem(row, 2, QTableWidgetItem(fmt_size(p.stat().st_size if p.exists() else None)))
        if self.lut_prebuilt_pack:
            self.lut_prebuilt_label.setText(f"已选在线 LUT 包：{self.lut_prebuilt_pack.name}（将跳过转换，直接写入存储卡）")
            self.lut_prebuilt_label.show()
            self.lut_files_info.setText("当前队列：1 个已转换的 .zplook 包")
        else:
            self.lut_prebuilt_label.hide()
            if self.lut_files:
                self.lut_files_info.setText(f"当前队列：{len(self.lut_files)} 个 .cube 文件（单包最多 {lut_tools.MAX_PACK_LOOKS} 个）")
            else:
                self.lut_files_info.setText("尚未选择 LUT 文件")
        self._update_lut_buttons()

    def _update_lut_buttons(self) -> None:
        if not hasattr(self, "lut_start_btn"):
            return
        ready = bool(self.lut_target_root and (self.lut_files or self.lut_prebuilt_pack))
        self.lut_start_btn.setEnabled(ready and not self.lut_busy)
        self.lut_add_btn.setEnabled(not self.lut_busy)
        self.lut_clear_btn.setEnabled(not self.lut_busy and bool(self.lut_files or self.lut_prebuilt_pack))
        self.lut_target_combo.setEnabled(not self.lut_busy)
        self.lut_source_combo.setEnabled(not self.lut_busy and not self.lut_prebuilt_pack)
        if hasattr(self, "lut_repo_check_btn"):
            self.lut_repo_check_btn.setEnabled(not self.lut_busy and not self.lut_repo_busy)
            self.lut_repo_url_edit.setEnabled(not self.lut_repo_busy)
            for attr in ("lut_search_btn", "lut_search_edit", "lut_source_filter", "lut_tag_filter", "lut_sort_combo"):
                widget = getattr(self, attr, None)
                if widget is not None:
                    widget.setEnabled(not self.lut_repo_busy)

    def start_lut_workflow(self) -> None:
        if self.lut_busy:
            return
        target = self.lut_target_root
        if not target:
            self.lut_result_label.setText("请先选择目标存储卡。")
            return
        if not self.lut_files and not self.lut_prebuilt_pack:
            self.lut_result_label.setText("请先拖入 .cube 文件，或从在线仓库下载 LUT 包。")
            return
        if self.lut_files:
            if len(self.lut_files) > lut_tools.MAX_PACK_LOOKS:
                self.lut_result_label.setText(f"单包最多 {lut_tools.MAX_PACK_LOOKS} 个 .cube，当前 {len(self.lut_files)} 个，请分批转换。")
                return
            missing = [p for p in self.lut_files if not p.is_file()]
            if missing:
                self.lut_result_label.setText(f"有 {len(missing)} 个文件已不存在，请重新拖入。")
                return
            work = runtime.data_dir() / "lut_work" / ("run-" + time.strftime("%Y%m%d-%H%M%S"))
            if work.exists():
                shutil.rmtree(work, ignore_errors=True)
            input_dir = work / "input"
            output = work / "custom-cubes.zplook"
            try:
                records = lut_tools.stage_cube_files(
                    self.lut_files, input_dir,
                    source_override=str(self.lut_source_combo.currentData() or "auto"),
                    source_overrides=self.lut_source_overrides,
                )
            except Exception as exc:
                self.lut_result_label.setText(f"准备 LUT 文件失败：{exc}")
                self._append_lut_log(f"[LUT] 准备失败：{exc}")
                return
            self.lut_pending_output = output
            self.lut_busy = True
            self.lut_status_pill.setText("正在转换 LUT…")
            self.lut_status_pill.set_kind("info")
            self.lut_result_label.setText("正在调用上游转换器，把 .cube 转成 A7R3 ZPLOOK01…")
            self.lut_progress.start(0, "正在转换 LUT…")
            self._append_lut_log(f"[LUT] 开始转换 {len(records)} 个 .cube 文件")
            for r in records:
                self._append_lut_log(f"[LUT]   {r['name']} → {r['source']}")
            self._update_lut_buttons()
            worker = LutWorker(self)
            self.lut_worker = worker
            worker.log.connect(self._append_lut_log)
            worker.finished.connect(self._on_lut_worker_finished)
            worker.failed.connect(self._on_lut_worker_failed)
            worker.convert({"mode": "dir", "dir": str(input_dir), "out_path": str(output)})
            return
        # prebuilt .zplook pack: validate and write directly
        try:
            lut_tools.validate_zplook(self.lut_prebuilt_pack)
        except Exception as exc:
            self.lut_result_label.setText(f"LUT 包校验失败：{exc}")
            return
        self._begin_lut_sd_write(Path(self.lut_prebuilt_pack))

    def _on_lut_worker_finished(self, result: dict[str, Any]) -> None:
        self.lut_worker = None
        out = result.get("output_path") or str(getattr(self, "lut_pending_output", ""))
        try:
            info = lut_tools.validate_zplook(out)
        except Exception as exc:
            self.lut_busy = False
            self.lut_progress.hide()
            self.lut_status_pill.setText("转换结果校验失败")
            self.lut_status_pill.set_kind("danger")
            self.lut_result_label.setText(f"转换器返回了结果，但校验失败：{exc}")
            self._append_lut_log(f"[LUT] 结果校验失败：{exc}")
            self._update_lut_buttons()
            self._report_error(
                "lut_conversion_failed", f"转换器返回了结果，但校验失败：{exc}",
                component="lut_worker", stage="lut_output_validation",
                exc_type=type(exc).__name__, user_facing_title="LUT 转换结果校验失败",
                extra_log=self._tail_ui_text(self.lut_log.toPlainText() if hasattr(self, "lut_log") else ""),
            )
            return
        self._append_lut_log(f"[LUT] 转换完成：{info['size']:,} 字节，SHA-256 {info['sha256'][:16]}…")
        self._begin_lut_sd_write(Path(out))

    def _on_lut_worker_failed(self, message: str) -> None:
        self.lut_worker = None
        self.lut_busy = False
        self.lut_progress.hide()
        self.lut_status_pill.setText("LUT 转换失败")
        self.lut_status_pill.set_kind("danger")
        self.lut_result_label.setText(message)
        self._append_lut_log(f"[LUT] {message}")
        self._update_lut_buttons()
        self._report_error(
            "lut_conversion_failed", message, component="lut_worker", stage="lut_conversion",
            exc_type="LutConversionError", user_facing_title="LUT 转换失败",
            extra_log=self._tail_ui_text(self.lut_log.toPlainText() if hasattr(self, "lut_log") else ""),
        )

    def _begin_lut_sd_write(self, pack_path: Path) -> None:
        try:
            payload_dir = runtime.data_dir() / "lut_work" / "payload"
            lut_tools.build_custom_lut_payload(pack_path, payload_dir)
            manager = SDCardManager(
                payload_dir, runtime.backup_root(),
                allow_test_targets=self.test_mode, test_target=self.test_target,
            )
        except Exception as exc:
            self.lut_busy = False
            self.lut_progress.hide()
            self.lut_status_pill.setText("写入准备失败")
            self.lut_status_pill.set_kind("danger")
            self.lut_result_label.setText(f"准备写入失败：{exc}")
            self._append_lut_log(f"[LUT] 准备写入失败：{exc}")
            self._update_lut_buttons()
            return
        self.lut_busy = True
        self.lut_install_manager = manager
        self.lut_status_pill.setText("正在写入存储卡…")
        self.lut_status_pill.set_kind("info")
        self.lut_result_label.setText("正在写入 LUT/custom-cubes.zplook（先备份旧文件，再原子写入并校验）…")
        self.lut_progress.start(0, "正在写入存储卡…")
        self._append_lut_log(f"[LUT] 开始写入 {self.lut_target_root}")
        self._update_lut_buttons()
        thread = SDInstallThread(manager, str(self.lut_target_root))
        self.lut_install_thread = thread
        thread.log.connect(self._append_lut_log)
        thread.progress.connect(self._on_lut_install_progress)
        thread.succeeded.connect(self._on_lut_install_done)
        thread.failed.connect(self._on_lut_install_failed)
        thread.start()

    def _on_lut_install_progress(self, done: int, total: int, text: str) -> None:
        self.lut_progress.update_progress(done, total, text)

    def _on_lut_install_done(self, result: dict[str, Any]) -> None:
        self.lut_busy = False
        self.lut_install_thread = None
        self.lut_progress.finish()
        self.lut_status_pill.setText("已写入存储卡")
        self.lut_status_pill.set_kind("success")
        backup_id = result.get("backup_id") or ""
        self.lut_result_label.setText(
            f"完成：LUT/custom-cubes.zplook 已写入 {self.lut_target_root}；"
            f"新增 {result.get('added', 0)}、更新 {result.get('updated', 0)}。"
            + (f" 备份编号：{backup_id}（可在「备份与回滚」页撤销）" if backup_id else "")
        )
        self._append_lut_log(f"[LUT] 写入完成：新增 {result.get('added', 0)}，更新 {result.get('updated', 0)}，备份 {backup_id}")
        self._update_lut_buttons()
        try:
            self.refresh_backups()
        except Exception:
            pass

    def _on_lut_install_failed(self, message: str, backup_id: str, rolled_back: bool) -> None:
        self.lut_busy = False
        self.lut_install_thread = None
        self.lut_progress.hide()
        self.lut_status_pill.setText("写入失败")
        self.lut_status_pill.set_kind("danger")
        self.lut_result_label.setText(
            message + (f"（备份 {backup_id}）" if backup_id else "")
            + ("；已自动回退" if rolled_back else "")
        )
        self._append_lut_log(f"[LUT] 写入失败：{message}")
        self._update_lut_buttons()
        self._report_error(
            "sd_install_failed", message, component="sd_manager", stage="lut_sd_write",
            exc_type="InstallFailed", user_facing_title="LUT 写入存储卡失败",
            extra_log=self._tail_ui_text(self.lut_log.toPlainText() if hasattr(self, "lut_log") else ""),
            context={"rolled_back": bool(rolled_back), "backup_id": backup_id},
        )
        try:
            self.refresh_backups()
        except Exception:
            pass

    # ------------------------------------------------------- LUT repo hook
    def _check_lut_repo(self, *_args) -> None:
        if self.lut_busy or self.lut_repo_busy:
            return
        url = self._effective_lut_repo_url()
        if not url:
            self.lut_repo_status.setText("未配置 LUT 仓库；可在「仓库设置」中填写其他仓库地址。")
            self._append_lut_log("[LUT] 在线仓库未配置，跳过")
            return
        try:
            client = lut_repo.LutRepositoryClient(url)
        except Exception as exc:
            self.lut_repo_status.setText(f"仓库地址无效：{exc}")
            return
        self.lut_repo_client = client
        self.lut_repo_busy = True
        self.lut_repo_status.setText("正在检查在线 LUT 仓库…")
        self._update_lut_buttons()
        query = self.lut_search_edit.text().strip() if hasattr(self, "lut_search_edit") else ""
        thread = LutRepoListThread(client, query)
        self.lut_repo_thread = thread
        thread.succeeded.connect(self._on_lut_repo_list)
        thread.failed.connect(self._on_lut_repo_failed)
        thread.start()

    def _on_lut_repo_list(self, packs: list) -> None:
        self.lut_repo_busy = False
        self.lut_repo_thread = None
        self.lut_repo_packs = list(packs)
        if hasattr(self, "lut_tag_filter"):
            current = self.lut_tag_filter.currentData()
            tags = sorted({str(t) for p in self.lut_repo_packs for t in (p.get("tags") or []) if str(t).strip()})
            self.lut_tag_filter.blockSignals(True)
            self.lut_tag_filter.clear()
            self.lut_tag_filter.addItem("全部标签", "")
            for tag in tags:
                self.lut_tag_filter.addItem(tag, tag)
            idx = self.lut_tag_filter.findData(current) if current else 0
            self.lut_tag_filter.setCurrentIndex(max(0, idx))
            self.lut_tag_filter.blockSignals(False)
        if self.lut_repo_packs:
            self.lut_repo_status.setText(f"仓库连接成功：找到 {len(self.lut_repo_packs)} 个 LUT 包。")
        else:
            self.lut_repo_status.setText("仓库连接成功，但没有可用的 LUT 包（需包含 id/name/format/download_url/sha256/size_bytes）。")
        self._append_lut_log(f"[LUT] 在线仓库返回 {len(self.lut_repo_packs)} 个包")
        self._apply_lut_filters()
        self._update_lut_buttons()

    def _on_lut_repo_failed(self, message: str) -> None:
        self.lut_repo_busy = False
        self.lut_repo_thread = None
        self.lut_repo_status.setText(f"在线仓库获取失败：{message}")
        self._append_lut_log(f"[LUT] 在线仓库失败：{message}")
        self._update_lut_buttons()

    def _download_lut_pack(self, pack: dict[str, Any]) -> None:
        if self.lut_busy or self.lut_repo_busy:
            return
        if self.lut_repo_client is None:
            try:
                self.lut_repo_client = lut_repo.LutRepositoryClient(self._effective_lut_repo_url())
            except Exception as exc:
                self.lut_repo_status.setText(f"仓库未连接：{exc}")
                return
        self.lut_repo_busy = True
        self.lut_repo_status.setText(f"正在下载并校验 {pack.get('name')} …")
        self.lut_repo_summary.setText(f"正在下载并校验：{pack.get('name')} …")
        self._update_lut_buttons()
        thread = LutRepoDownloadThread(self.lut_repo_client, pack, runtime.data_dir() / "lut_work" / "repo")
        self.lut_repo_thread = thread
        thread.succeeded.connect(self._on_lut_repo_download)
        thread.failed.connect(self._on_lut_repo_download_failed)
        thread.start()

    def _on_lut_repo_download(self, info: dict) -> None:
        self.lut_repo_busy = False
        self.lut_repo_thread = None
        path = Path(info["path"])
        if info.get("format") == "zplook":
            self.lut_prebuilt_pack = path
            self.lut_files = []
            self.lut_repo_status.setText(f"已下载并校验 {info.get('name')}（.zplook），可点击“一键开始”直接写入存储卡。")
        else:
            self.lut_prebuilt_pack = None
            self.lut_files.append(path)
            self.lut_source_overrides[str(path)] = str(info.get("source") or "std")
            self.lut_repo_status.setText(f"已下载并校验 {info.get('name')}（.cube），已加入转换队列。")
        self._append_lut_log(f"[LUT] 在线包已下载：{path.name}（{info.get('size_bytes')} B）")
        self._refresh_lut_queue_ui()
        if hasattr(self, "lut_tabs"):
            self.lut_tabs.setCurrentIndex(1)
        self.lut_result_label.setText(
            f"已下载并校验：{info.get('name')}。请在「转换 / 写入存储卡」页签选择目标存储卡，然后点击「一键开始」。"
        )
        self._append_lut_log("[LUT] 已切换到「转换 / 写入存储卡」页签，请选择目标存储卡并点击一键开始")

    def _on_lut_repo_download_failed(self, message: str) -> None:
        self.lut_repo_busy = False
        self.lut_repo_thread = None
        self.lut_repo_status.setText(f"下载失败：{message}")
        self._append_lut_log(f"[LUT] 在线包下载失败：{message}")
        self._update_lut_buttons()

    # ------------------------------------------------------- APP self-update
    def _on_app_update_clicked(self) -> None:
        if self.app_update_downloaded is not None:
            self._launch_downloaded_update()
        elif self.app_update_info and self.app_update_info.get("available"):
            self._download_app_update()
        else:
            self._check_app_update(auto=False)

    def _check_app_update(self, *, auto: bool = False) -> None:
        if self.app_update_busy:
            return
        self.app_update_busy = True
        if hasattr(self, "app_update_btn"):
            self.app_update_btn.setText("正在检查软件更新…")
            self.app_update_btn.setEnabled(False)
        thread = AppUpdateCheckThread(self)
        self.app_update_thread = thread
        thread.succeeded.connect(self._on_app_update_checked)
        thread.failed.connect(lambda msg: self._on_app_update_failed(msg, auto=auto))
        thread.start()

    def _on_app_update_checked(self, info: dict[str, Any]) -> None:
        self.app_update_busy = False
        self.app_update_thread = None
        self.app_update_info = info
        if hasattr(self, "app_update_btn"):
            self.app_update_btn.setEnabled(True)
        if info.get("available"):
            latest = info.get("latest")
            if hasattr(self, "app_update_btn"):
                self.app_update_btn.setText(f"发现新版 v{latest} · 下载并运行")
            self._append_activity_plain(f"[软件更新] 发现新版本 v{latest}（当前 v{info.get('current')}）")
        else:
            if hasattr(self, "app_update_btn"):
                self.app_update_btn.setText(f"已是最新版本 v{info.get('current')}")
                QTimer.singleShot(6000, lambda: self.app_update_btn.setText("检查软件更新")
                                  if not self.app_update_busy and not (self.app_update_info or {}).get("available") else None)
            self._append_activity_plain(f"[软件更新] 已是最新版本 v{info.get('current')}")

    def _on_app_update_failed(self, message: str, *, auto: bool = False) -> None:
        self.app_update_busy = False
        self.app_update_thread = None
        if hasattr(self, "app_update_btn"):
            self.app_update_btn.setEnabled(True)
            self.app_update_btn.setText("检查软件更新")
        self._append_activity_plain(f"[软件更新] 检查失败：{message}")
        if not auto:
            self._report_error(
                "app_update_failed", message, component="app_updater", severity="warning",
                stage="app_update_check", exc_type="AppUpdateError",
                user_facing_title="检查软件更新失败",
                extra_log=self._tail_ui_text(self.activity_log.toPlainText() if hasattr(self, "activity_log") else ""),
            )
        if not auto and hasattr(self, "app_update_btn"):
            self.app_update_btn.setToolTip(message)

    def _download_app_update(self) -> None:
        if self.app_update_busy or not self.app_update_info or not self.app_update_info.get("available"):
            return
        self.app_update_busy = True
        if hasattr(self, "app_update_btn"):
            self.app_update_btn.setText("正在下载新版本…")
            self.app_update_btn.setEnabled(False)
        thread = AppUpdateDownloadThread(self.app_update_info)
        self.app_update_thread = thread
        thread.progress.connect(self._on_app_update_progress)
        thread.succeeded.connect(self._on_app_update_downloaded)
        thread.failed.connect(self._on_app_update_download_failed)
        thread.start()

    def _on_app_update_progress(self, done: int, total: int) -> None:
        if hasattr(self, "app_update_btn") and total > 0:
            self.app_update_btn.setText(f"下载新版本 {done / 1048576:.1f}/{total / 1048576:.1f} MB…")

    def _on_app_update_downloaded(self, info: dict[str, Any]) -> None:
        self.app_update_busy = False
        self.app_update_thread = None
        path = Path(info["path"])
        self.app_update_downloaded = path
        latest = info.get("latest")
        if hasattr(self, "app_update_btn"):
            self.app_update_btn.setEnabled(True)
            self.app_update_btn.setText(f"运行新版 v{latest}")
        self._append_activity_plain(f"[软件更新] 已下载并校验 v{latest}：{path}")
        answer = QMessageBox.question(
            self, "软件更新",
            f"新版本 v{latest} 已下载并通过 SHA-256 校验。\n\n是否立即运行新版本？\n{path}",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            QMessageBox.StandardButton.Yes,
        )
        if answer == QMessageBox.StandardButton.Yes:
            self._launch_downloaded_update()

    def _launch_downloaded_update(self) -> None:
        path = self.app_update_downloaded
        if path is None or not path.is_file():
            return
        try:
            if hasattr(os, "startfile"):
                os.startfile(str(path))  # type: ignore[attr-defined]
            else:
                QDesktopServices.openUrl(QUrl.fromLocalFile(str(path)))
            self._append_activity_plain(f"[软件更新] 已启动新版本：{path.name}")
        except Exception as exc:
            QMessageBox.warning(self, "软件更新", f"无法启动新版本：{exc}\n请手动打开：{path}")

    def _on_app_update_download_failed(self, message: str) -> None:
        self.app_update_busy = False
        self.app_update_thread = None
        if hasattr(self, "app_update_btn"):
            self.app_update_btn.setEnabled(True)
            self.app_update_btn.setText("重试下载新版本")
        self._append_activity_plain(f"[软件更新] 下载失败：{message}")
        self._report_error(
            "app_update_failed", message, component="app_updater", severity="warning",
            stage="app_update_download", exc_type="AppUpdateDownloadError",
            user_facing_title="下载软件更新失败",
            extra_log=self._tail_ui_text(self.activity_log.toPlainText() if hasattr(self, "activity_log") else ""),
        )
        QMessageBox.warning(self, "软件更新", f"下载新版本失败：{message}")

    # ------------------------------------------------------- FEATURES page
    def _build_features_page(self) -> QWidget:
        scroll, layout = self._new_page()
        status = Pill("准备获取上游功能…", "neutral")
        self.features_status_pill = status
        refresh_btn = QPushButton("刷新在线功能")
        refresh_btn.setObjectName("secondaryButton")
        refresh_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        refresh_btn.clicked.connect(lambda: self.refresh_features(force=True))
        self.features_refresh_btn = refresh_btn
        right = QWidget()
        right_row = QHBoxLayout(right)
        right_row.setContentsMargins(0, 0, 0, 0)
        right_row.setSpacing(8)
        right_row.addWidget(status)
        right_row.addWidget(refresh_btn)
        header = self._header(
            "上游功能",
            "在线获取拓展菜单的全部功能；这是上游仓库功能的宣传页，不代表随包插件已包含所有源码功能",
            right,
        )
        layout.addWidget(header)
        self.features_browser = QTextBrowser()
        self.features_browser.setOpenExternalLinks(True)
        self.features_browser.setMinimumHeight(620)
        self.features_browser.setStyleSheet("QTextBrowser { background: #FFFFFF; border: 1px solid #E2EAF6; border-radius: 18px; padding: 20px 22px; }")
        layout.addWidget(self.features_browser)
        data = upstream_features.load_cached_features() or upstream_features.bundled_features()
        if data:
            self.features_data = data
            self.features_browser.setHtml(upstream_features.build_features_html(data))
            source = data.get("source")
            self.features_status_pill.setText("本地缓存" if source == "cache" else "内置清单（离线）")
            self.features_status_pill.set_kind("info")
        else:
            self.features_browser.setHtml("<p>尚未获取上游功能清单。点击“刷新在线功能”从 GitHub 获取。</p>")
        layout.addStretch(1)
        return scroll

    def refresh_features(self, *, force: bool = False) -> None:
        if self.features_loading:
            return
        if not force and self.features_loaded_once:
            return
        self.features_loading = True
        if hasattr(self, "features_status_pill"):
            self.features_status_pill.setText("正在在线获取…")
            self.features_status_pill.set_kind("info")
        if hasattr(self, "features_refresh_btn"):
            self.features_refresh_btn.setEnabled(False)
        thread = FeaturesFetchThread(self)
        self.features_thread = thread
        thread.succeeded.connect(self._on_features_loaded)
        thread.failed.connect(self._on_features_failed)
        thread.start()

    def _on_features_loaded(self, data: dict[str, Any]) -> None:
        self.features_loading = False
        self.features_thread = None
        self.features_loaded_once = True
        self.features_data = data
        if hasattr(self, "features_refresh_btn"):
            self.features_refresh_btn.setEnabled(True)
        if hasattr(self, "features_browser"):
            self.features_browser.setHtml(upstream_features.build_features_html(data))
        source = data.get("source")
        if hasattr(self, "features_status_pill"):
            if source == "online":
                self.features_status_pill.setText("在线获取成功")
                self.features_status_pill.set_kind("success")
            elif source == "cache":
                self.features_status_pill.setText("在线失败 · 显示缓存")
                self.features_status_pill.set_kind("warning")
            else:
                self.features_status_pill.setText("离线内置清单")
                self.features_status_pill.set_kind("warning")
        self._append_activity_plain(f"[上游功能] 已加载 {len(data.get('features') or [])} 项（{source}）")

    def _on_features_failed(self, message: str) -> None:
        self.features_loading = False
        self.features_thread = None
        if hasattr(self, "features_refresh_btn"):
            self.features_refresh_btn.setEnabled(True)
        if hasattr(self, "features_status_pill"):
            self.features_status_pill.setText("在线获取失败")
            self.features_status_pill.set_kind("danger")
        if not self.features_data and hasattr(self, "features_browser"):
            self.features_browser.setHtml(f"<p>在线获取上游功能失败：{html.escape(message)}</p><p>请检查网络后点击“刷新在线功能”。</p>")
        self._append_activity_plain(f"[上游功能] 在线获取失败：{message}")

    # ------------------------------------------------- release-version selector
    def _build_release_version_card(self) -> QWidget:
        card = Card(margins=(18, 14, 18, 14), spacing=7)
        card.body.addWidget(label("内存注入插件版本（上游 Releases）", "sectionTitle"))
        card.body.addWidget(label(
            "选择上游 GitHub Releases 中的内存注入主插件 PLUGIN.SO 版本。只更新应用的私有资源副本，"
            "不会自动写 SD 卡；切换后仍需到「一键固化」页写入存储卡才会生效。",
            "sectionSub", wrap=True,
        ))
        hint = QLabel("默认内置上游最新稳定版（当前 v3.6.1）；联网检查到更新的稳定版会自动更新到最新，离线时沿用上次联网成功的最新版。切换只更新应用的私有资源副本，不会自动写 SD 卡；仍需到「一键固化」页写入存储卡后生效。")
        hint.setWordWrap(True)
        hint.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        hint.setStyleSheet(
            "QLabel { color: #174A86; background: #EEF6FF; border: 1px solid #CFE2FB;"
            " border-radius: 9px; padding: 8px 10px; font-size: 12px; }"
        )
        card.body.addWidget(hint)
        row = QHBoxLayout()
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(8)
        row.addWidget(label("可用版本", "panelTitle"), 0, Qt.AlignmentFlag.AlignVCenter)
        self.release_combo = QComboBox()
        self.release_combo.setMinimumWidth(330)
        self.release_combo.setCursor(Qt.CursorShape.PointingHandCursor)
        self.release_combo.currentIndexChanged.connect(self._on_release_selection_changed)
        row.addWidget(self.release_combo, 1)
        self.release_apply_btn = QPushButton("应用所选版本")
        self.release_apply_btn.setObjectName("secondaryButton")
        self.release_apply_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.release_apply_btn.clicked.connect(self._on_release_apply_clicked)
        row.addWidget(self.release_apply_btn, 0, Qt.AlignmentFlag.AlignVCenter)
        self.release_refresh_btn = QPushButton("刷新版本列表")
        self.release_refresh_btn.setObjectName("linkButton")
        self.release_refresh_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.release_refresh_btn.clicked.connect(lambda: self._start_release_action("refresh"))
        row.addWidget(self.release_refresh_btn, 0, Qt.AlignmentFlag.AlignVCenter)
        card.body.addLayout(row)
        self.release_catalog_label = label("", "tiny", wrap=True)
        card.body.addWidget(self.release_catalog_label)
        self.release_current_label = label("", "sectionSub", wrap=True)
        self.release_current_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        card.body.addWidget(self.release_current_label)
        self.release_detail_label = label("", "sectionSub", wrap=True)
        self.release_detail_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        card.body.addWidget(self.release_detail_label)
        self.release_status_label = label("", "tiny", wrap=True)
        self.release_status_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        card.body.addWidget(self.release_status_label)

        if self.release_manager is not None:
            try:
                self.release_catalog = self.release_manager.catalog(allow_network=False)
            except Exception as exc:
                self.release_catalog = {"releases": [], "source": "", "fetched_at": "",
                                        "error": f"读取版本列表失败：{exc}"}
        else:
            self.release_catalog = {"releases": [], "source": "", "fetched_at": "",
                                    "error": self._overlay_error or "上游版本管理不可用"}
        self._populate_release_versions(self.release_catalog)
        self._refresh_release_current_label()
        return card

    def _release_by_index(self, index: int) -> dict[str, Any] | None:
        if index is None or index < 0 or index >= len(self.release_versions):
            return None
        return self.release_versions[index]

    def _populate_release_versions(self, catalog: dict[str, Any] | None = None, *,
                                   select_version: str | None = None) -> None:
        if not hasattr(self, "release_combo"):
            return
        if catalog is not None:
            self.release_catalog = catalog
        releases = list(self.release_catalog.get("releases") or [])
        self.release_versions = releases
        current = str((self.meta or {}).get("memory_plugin_version") or "")
        model = QStandardItemModel()
        desired: int | None = None
        for rel in releases:
            ver = str(rel.get("version") or "")
            text = str(rel.get("display_label") or rel.get("tag") or ver)
            if ver == current:
                text = f"{text} · 当前使用"
            item = QStandardItem(text)
            item.setData(ver, Qt.ItemDataRole.UserRole)
            selectable = bool(rel.get("selectable"))
            if not selectable:
                item.setFlags(item.flags() & ~Qt.ItemFlag.ItemIsEnabled & ~Qt.ItemFlag.ItemIsSelectable)
                item.setForeground(QBrush(QColor("#8A98AE")))
            else:
                item.setForeground(QBrush(QColor("#1F2D45")))
            model.appendRow(item)
            row_index = model.rowCount() - 1
            if select_version and ver == str(select_version):
                desired = row_index
            elif desired is None and ver == current:
                desired = row_index
        self.release_combo.blockSignals(True)
        self.release_combo.clear()
        self.release_combo.setModel(model)
        self.release_model = model
        if releases:
            self.release_combo.setCurrentIndex(desired if desired is not None else 0)
        else:
            self.release_combo.setCurrentIndex(-1)
        self.release_combo.blockSignals(False)
        self._refresh_release_catalog_label()
        self._on_release_selection_changed()

    def _refresh_release_catalog_label(self) -> None:
        if not hasattr(self, "release_catalog_label"):
            return
        source = str(self.release_catalog.get("source") or "")
        source_text = {
            "github": "GitHub Releases（在线）",
            "cache": "GitHub Releases（缓存）",
            "seed": "内置版本目录（离线）",
        }.get(source, "不可用" if self.release_manager is None else source or "未获取")
        text = f"版本目录：{source_text}"
        fetched = str(self.release_catalog.get("fetched_at") or "")
        if source in ("github", "cache") and fetched:
            text += f" · {fetched}"
        error = str(self.release_catalog.get("error") or "")
        if error and source in ("seed", "cache"):
            text += f" · {error}"
        elif not error and self.release_manager is None:
            text += f" · {self._overlay_error or '上游副本初始化失败'}"
        self.release_catalog_label.setText(text)

    def _refresh_release_current_label(self) -> None:
        if not hasattr(self, "release_current_label"):
            return
        meta = self.meta or {}
        ver = str(meta.get("memory_plugin_version") or "")
        if not ver:
            self.release_current_label.setText("当前内存注入插件：未知（请刷新资源包）")
            return
        tag = str(meta.get("memory_plugin_tag") or f"v{ver}")
        size = int(meta.get("memory_plugin_size") or 0)
        sha = str(meta.get("memory_plugin_sha256") or "")
        source = str(meta.get("memory_plugin_source") or "")
        source_text = {"bundled": "随包内置", "auto": "自动更新", "manual": "手动选择"}.get(source, source)
        extra = f" · {source_text}" if source_text else ""
        self.release_current_label.setText(
            f"当前内存注入插件：v{ver}（上游 Release {tag}{extra}）· "
            f"PLUGIN.SO {size:,} B · SHA-256 {sha[:12]}…"
        )

    def _on_release_selection_changed(self, _index: int = 0) -> None:
        if not hasattr(self, "release_combo"):
            return
        rel = self._release_by_index(self.release_combo.currentIndex())
        if not rel:
            self.release_detail_label.setText("没有可用的版本；请联网后点击「刷新版本列表」。")
        else:
            parts = [f"所选 {rel.get('tag')}：{rel.get('name') or ''}"]
            if rel.get("published_at"):
                parts.append(f"发布 {str(rel.get('published_at'))[:10]}")
            plugin = release_versions.plugin_asset(rel)
            if plugin:
                parts.append(f"PLUGIN.SO {int(plugin.get('size') or 0):,} B · "
                             f"SHA-256 {str(plugin.get('sha256') or '')[:12]}…")
            self.release_detail_label.setText(" · ".join(parts))
        self._refresh_release_buttons()

    def _refresh_release_buttons(self) -> None:
        if not hasattr(self, "release_apply_btn"):
            return
        busy = bool(
            self.release_busy
            or (self.release_thread is not None and self.release_thread.isRunning())
            or self.update_busy
            or (self.update_thread is not None and self.update_thread.isRunning())
        )
        rel = self._release_by_index(self.release_combo.currentIndex())
        can_apply = bool(self.release_manager is not None and rel
                         and rel.get("selectable") and not busy)
        self.release_apply_btn.setEnabled(can_apply)
        self.release_refresh_btn.setEnabled(self.release_manager is not None and not busy)
        self.release_combo.setEnabled(self.release_manager is not None and not busy)
        self.release_apply_btn.setText("应用中…" if busy else "应用所选版本")

    def _on_release_apply_clicked(self) -> None:
        rel = self._release_by_index(self.release_combo.currentIndex())
        if not rel:
            return
        if not rel.get("selectable"):
            return
        self._start_release_action("apply", version=str(rel.get("version") or ""))

    def _start_release_action(self, action: str, *, version: str | None = None,
                              force: bool = True) -> None:
        if self.release_manager is None:
            QMessageBox.warning(self, "版本管理不可用", self._overlay_error or "上游版本管理暂不可用。")
            return
        if self._update_in_progress():
            QMessageBox.information(
                self, "请稍候",
                "上游资源正在检查或更新，请等待完成后再切换版本。更新只修改应用私有副本，不会自动写 SD 卡。",
            )
            return
        if ((self.sd_thread is not None and self.sd_thread.isRunning())
                or (self.rollback_thread is not None and self.rollback_thread.isRunning())
                or self.camera_busy):
            QMessageBox.information(
                self, "请稍候",
                "存储卡写入/回滚或相机操作正在进行，完成后再切换内存注入插件版本。",
            )
            return
        self.release_busy = True
        self.release_last_action = action
        self.release_status_kind = "info"
        if action == "refresh":
            self.release_status_text = "正在刷新 GitHub Releases 版本列表…"
        elif action == "apply":
            self.release_status_text = f"正在下载并校验 v{version} 的 Release 文件…（只更新应用私有副本，不会写 SD 卡）"
        else:
            self.release_status_text = "正在检查上游版本…"
        self.release_status_label.setText(self.release_status_text)
        self._refresh_release_buttons()
        thread = ReleaseVersionThread(self.release_manager, action, version=version, force=force)
        self.release_thread = thread
        thread.log.connect(self._on_release_log)
        thread.succeeded.connect(self._on_release_done)
        thread.failed.connect(self._on_release_failed)
        thread.finished.connect(self._on_release_thread_finished)
        thread.start()

    def _on_release_log(self, line: str) -> None:
        log.info("[release-version] %s", line)
        if hasattr(self, "activity_log"):
            self.activity_log.append_line(line)
        self.release_status_text = line
        if hasattr(self, "release_status_label"):
            self.release_status_label.setText(line)

    def _on_release_done(self, result: dict[str, Any]) -> None:
        self.release_busy = False
        action = getattr(self, "release_last_action", "")
        if action == "refresh":
            self.release_catalog = dict(result)
            self.release_catalog.setdefault("current", self.release_manager.current_applied_info()
                                             if self.release_manager is not None else {})
            self._populate_release_versions(self.release_catalog)
            count = len(self.release_versions)
            error = str(self.release_catalog.get("error") or "")
            if error and self.release_catalog.get("source") not in ("github", "cache"):
                self.release_status_kind = "warning"
                self.release_status_text = f"版本列表刷新失败，显示的是本地目录（{count} 个版本）：{error}"
            else:
                self.release_status_kind = "success"
                self.release_status_text = f"版本列表已刷新：共 {count} 个可选版本。"
            self.release_status_label.setText(self.release_status_text)
            if hasattr(self, "activity_log"):
                self.activity_log.append_line(f"[版本] {self.release_status_text}")
            self._refresh_release_buttons()
            return
        ver = str(result.get("version") or "")
        tag = str(result.get("tag") or f"v{ver}")
        changed = bool(result.get("updated"))
        if changed:
            self.release_status_kind = "success"
            self.release_status_text = (
                f"已切换到内存注入插件 v{ver}（上游 Release {tag}，手动选择）。"
                "只更新了应用私有副本，请到「一键固化」页写入 SD 卡后才会生效。"
            )
        else:
            self.release_status_kind = "success"
            self.release_status_text = f"当前已是内存注入插件 v{ver}（上游 Release {tag}），无需重复应用。"
        self.release_status_text_value = self.release_status_text
        # Refresh the catalog (the manager already wrote its cache) and reload
        # the payload so the UI shows the actual selected version's hashes.
        try:
            if self.release_manager is not None:
                self.release_catalog = self.release_manager.catalog(allow_network=False)
        except Exception:
            pass
        if changed:
            self._reload_active_payload()
        else:
            self._refresh_meta_ui()
        self._populate_release_versions(self.release_catalog, select_version=ver)
        self.release_status_label.setText(self.release_status_text)
        if hasattr(self, "activity_log"):
            self.activity_log.append_line(f"[版本] {self.release_status_text}")
        self._refresh_release_buttons()

    def _on_release_failed(self, message: str) -> None:
        self.release_busy = False
        current = str((self.meta or {}).get("memory_plugin_version") or "?")
        self.release_status_kind = "warning"
        self.release_status_text = f"版本操作失败，保留当前 v{current}：{message}"
        if hasattr(self, "release_status_label"):
            self.release_status_label.setText(self.release_status_text)
        log.warning("release version action failed: %s", message)
        if hasattr(self, "activity_log"):
            self.activity_log.append_line(f"[版本操作失败，保留当前 v{current}] {message}")
        self._report_error(
            "release_apply_failed", message, component="release_manager", severity="warning",
            stage="release_apply", exc_type="ReleaseVersionError",
            user_facing_title="内存注入插件版本切换失败",
            extra_log=self._tail_ui_text(self.release_status_label.text() if hasattr(self, "release_status_label") else ""),
        )
        # Put the selector back on the version that is actually applied.
        combo = getattr(self, "release_combo", None)
        if combo is not None:
            for i, rel in enumerate(self.release_versions):
                if str(rel.get("version") or "") == current:
                    combo.blockSignals(True)
                    combo.setCurrentIndex(i)
                    combo.blockSignals(False)
                    break
        self._refresh_release_buttons()

    def _on_release_thread_finished(self) -> None:
        if self.release_thread is not None:
            self.release_thread.deleteLater()
        self.release_thread = None
        if self.release_busy:
            self.release_busy = False
            current = str((self.meta or {}).get("memory_plugin_version") or "?")
            self.release_status_text = f"版本操作未完成，保留当前 v{current}。"
            if hasattr(self, "release_status_label"):
                self.release_status_label.setText(self.release_status_text)
        self._refresh_release_buttons()

    def _build_resources_page(self) -> QWidget:
        scroll, layout = self._new_page()
        self.resource_pill = Pill("SHA-256 校验通过", "success")
        layout.addWidget(self._header(
            "随包资源包",
            "写入到 SD 卡根目录的完整文件清单。每次启动都会重新校验随包资源。",
            self.resource_pill,
        ))

        layout.addWidget(self._build_release_version_card())

        update_card = Card(margins=(18, 14, 18, 14), spacing=6)
        upd_head = QHBoxLayout()
        upd_head.setContentsMargins(0, 0, 0, 0)
        upd_head.setSpacing(9)
        upd_title = QVBoxLayout()
        upd_title.setContentsMargins(0, 0, 0, 0)
        upd_title.setSpacing(2)
        upd_title.addWidget(label("上游仓库自动更新", "sectionTitle"))
        upd_title.addWidget(label(
            "自动同步 GitHub main 的相机工具与基础资源到应用私有副本；内存注入主插件联网时自动更新到上游最新稳定版，"
            "离线时沿用上次联网成功的最新版（随包默认 v3.6.1）。不会自动写 SD 卡，也不会碰相机。",
            "sectionSub", wrap=True,
        ))
        upd_head.addLayout(upd_title, 1)
        self.update_pill = Pill("等待检查", "neutral")
        upd_head.addWidget(self.update_pill, 0, Qt.AlignmentFlag.AlignVCenter)
        self.update_btn = QPushButton("检查并更新仓库")
        self.update_btn.setObjectName("secondaryButton")
        self.update_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.update_btn.clicked.connect(lambda: self.start_update(auto=False))
        upd_head.addWidget(self.update_btn, 0, Qt.AlignmentFlag.AlignVCenter)
        update_card.body.addLayout(upd_head)
        self.update_current_label = label("", "sectionSub", wrap=True)
        update_card.body.addWidget(self.update_current_label)
        self.update_detail_label = label("", "sectionSub", wrap=True)
        self.update_detail_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        update_card.body.addWidget(self.update_detail_label)
        upd_foot = QHBoxLayout()
        upd_foot.setContentsMargins(0, 0, 0, 0)
        upd_foot.setSpacing(10)
        self.auto_update_cb = QCheckBox("启动时自动检查上游资源与内存注入插件版本")
        self.auto_update_cb.toggled.connect(self._on_auto_update_toggled)
        upd_foot.addWidget(self.auto_update_cb)
        upd_foot.addStretch(1)
        upd_foot.addWidget(label("仅更新应用本地副本 · Git blob / Release SHA-256 校验", "tiny"))
        update_card.body.addLayout(upd_foot)
        self.update_progress = InlineProgress()
        update_card.body.addWidget(self.update_progress)
        layout.addWidget(update_card)

        report_row = QHBoxLayout()
        report_row.setContentsMargins(2, 0, 2, 0)
        report_row.setSpacing(10)
        self.error_report_cb = QCheckBox("出错时自动上传错误日志与设备信息（含 IP、电脑/相机信息；不上传照片或 LUT 内容）")
        self.error_report_cb.setChecked(bool(self.error_report_enabled))
        self.error_report_cb.toggled.connect(self._on_error_report_toggled)
        report_row.addWidget(self.error_report_cb)
        report_row.addStretch(1)
        report_row.addWidget(label("仅管理员后台可见 · 可在此关闭", "tiny"))
        layout.addLayout(report_row)

        summary_row = QHBoxLayout()
        summary_row.setContentsMargins(0, 0, 0, 0)
        summary_row.setSpacing(12)
        self.resource_summary_values: list[QLabel] = []
        for heading, value, note in [
            ("当前内存注入插件", f"v{self.meta.get('memory_plugin_version', '未知')}", "默认内置最新稳定版；联网自动更新到最新，离线沿用上次联网版本；也可手动切换"),
            ("上游仓库基线", f"main@{self.meta.get('upstream_commit_short', 'unknown')}", "工具与未映射资源来自此基线"),
            ("固件入口加载器", f"{self.meta.get('loader_size', 0):,} B", "仅安装相机入口时写入；不受日常换卡影响"),
        ]:
            card = Card(object_name="statCard", margins=(16, 13, 16, 13), spacing=3)
            card.body.addWidget(label(heading, "sectionSub"))
            val = label(value, "valueLabel", wrap=True)
            card.body.addWidget(val)
            self.resource_summary_values.append(val)
            card.body.addWidget(label(note, "tiny", wrap=True))
            card.setMinimumHeight(105)
            summary_row.addWidget(card, 1)
        layout.addLayout(summary_row)

        files_card = Card()
        files_card.body.addWidget(label("随包文件", "sectionTitle"))
        self.files_card_sub = label(
            f"{len(self.payload['files'])} 个文件 · 共 {fmt_size(self.payload['total_size'])} · 所有文件的 SHA-256 均已验证",
            "sectionSub", wrap=True,
        )
        files_card.body.addWidget(self.files_card_sub)
        self.files_table = QTableWidget()
        self.files_table.setColumnCount(4)
        self.files_table.setHorizontalHeaderLabels(["卡上路径", "大小", "SHA-256（前 16 位）", "说明"])
        self.files_table.verticalHeader().setVisible(False)
        self.files_table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.files_table.setSelectionMode(QAbstractItemView.SelectionMode.NoSelection)
        self.files_table.setFocusPolicy(Qt.FocusPolicy.NoFocus)
        self.files_table.setShowGrid(False)
        self.files_table.setAlternatingRowColors(True)
        self.files_table.horizontalHeader().setSectionResizeMode(0, QHeaderView.ResizeMode.Stretch)
        self.files_table.horizontalHeader().setSectionResizeMode(1, QHeaderView.ResizeMode.Fixed)
        self.files_table.horizontalHeader().setSectionResizeMode(2, QHeaderView.ResizeMode.Fixed)
        self.files_table.horizontalHeader().setSectionResizeMode(3, QHeaderView.ResizeMode.Stretch)
        self.files_table.setColumnWidth(1, 88)
        self.files_table.setColumnWidth(2, 155)
        self._populate_files_table()
        files_card.body.addWidget(self.files_table)
        row = QHBoxLayout()
        row.setContentsMargins(0, 4, 0, 0)
        row.setSpacing(8)
        open_payload = QPushButton("打开随包资源目录")
        open_payload.setObjectName("secondaryButton")
        open_payload.setCursor(Qt.CursorShape.PointingHandCursor)
        open_payload.clicked.connect(lambda: self._open_local(runtime.payload_root()))
        row.addWidget(open_payload)
        recheck = QPushButton("重新校验随包资源")
        recheck.setObjectName("secondaryButton")
        recheck.setCursor(Qt.CursorShape.PointingHandCursor)
        recheck.clicked.connect(self.recheck_payload)
        row.addWidget(recheck)
        row.addStretch(1)
        backup_open = QPushButton("打开电脑备份目录")
        backup_open.setObjectName("linkButton")
        backup_open.setCursor(Qt.CursorShape.PointingHandCursor)
        backup_open.clicked.connect(lambda: self._open_local(runtime.backup_root(), create=True))
        row.addWidget(backup_open)
        files_card.body.addLayout(row)
        layout.addWidget(files_card)

        safe_card = Card()
        safe_card.body.addWidget(label("卡上数据的边界", "sectionTitle"))
        safe_card.body.addWidget(label(
            f"本工具只会处理上面列出的 {len(self.payload['files'])} 个受管理文件（A7R3EXT/ 以及 2 个内置 LUT 文件名）。"
            "其余内容一律原样保留；写入前仅备份“本次会被替换”的文件，不复制照片或视频。",
            "sectionSub", wrap=True,
        ))
        cols = QHBoxLayout()
        cols.setContentsMargins(0, 0, 0, 0)
        cols.setSpacing(12)
        keep = Card(object_name="neutralPanel", margins=(16, 13, 16, 13), spacing=5)
        keep.body.addWidget(label("不会被改动", "panelTitle"))
        keep.body.addWidget(label(
            "• A7R3EXT/CONFIG.CFG、DCAL.CFG、DEXP_IDX.TXT\n"
            "• DCIM/ 照片与视频、所有相机目录\n"
            "• 卡上的其他 *.zplook 自定义 LUT\n"
            "• SHUTTER_SFX/ 快门音效、GYRO/ 等数据",
            "panelText", wrap=True,
        ))
        cols.addWidget(keep, 1)
        managed = Card(object_name="infoPanel", margins=(16, 13, 16, 13), spacing=5)
        managed.body.addWidget(label("每次写入会校验的 LUT 文件名", "panelTitle"))
        managed.body.addWidget(label(
            "• LUT/default-18.bin（内置 18 组）\n"
            "• LUT/a7r3-log-rec709.zplook（Log / HLG 还原）\n"
            "随包不包含任何自定义/私有 LUT 合集。你自己放入的其他 LUT 不属于受管理文件，"
            "写入、更新和回滚都会原样保留；若卡上已有同名内置 LUT，会先备份再替换，可回滚。",
            "panelText", wrap=True,
        ))
        cols.addWidget(managed, 1)
        safe_card.body.addLayout(cols)
        layout.addWidget(safe_card)

        activity = Card()
        activity.body.addWidget(label("操作日志", "sectionTitle"))
        self.activity_log = LogBox(min_height=150)
        activity.body.addWidget(self.activity_log)
        layout.addWidget(activity)
        layout.addStretch(1)
        return scroll

    def _populate_files_table(self) -> None:
        files = self.payload["files"]
        self.files_table.setRowCount(len(files))
        self.files_table.verticalHeader().setDefaultSectionSize(38)
        for r, f in enumerate(files):
            rel = f["path"]
            vals = [rel, fmt_size(f["size"]), f["sha256"][:16] + "…", FILE_NOTES.get(rel, "随包资源")]
            for c, val in enumerate(vals):
                item = QTableWidgetItem(val)
                item.setToolTip(f["sha256"] if c == 2 else rel)
                if c == 1:
                    item.setTextAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
                if c == 2:
                    item.setFont(QFont("Cascadia Mono", 9))
                self.files_table.setItem(r, c, item)
        self.files_table.setFixedHeight(40 + len(files) * 38 + 6)

    # -------------------------------------------------------------- CAMERA
    def _build_camera_page(self) -> QWidget:
        scroll, layout = self._new_page()
        self.admin_pill = Pill("正在检查管理员权限…", "neutral")
        layout.addWidget(self._header(
            "相机入口",
            "把通用加载器写入相机一次，之后便能在冷启动后从 SD 卡加载最新插件。",
            self.admin_pill,
        ))

        self.admin_banner = Banner(
            "warning", "相机操作需要管理员权限",
            "SD 卡写入和回滚不需要管理员。要连接相机、临时切换 USB 驱动并写入入口，需要以管理员身份重新打开应用。"
            "重新打开后仍会停在这个页面。",
            action_text="以管理员身份重启",
            action_callback=self.on_elevate,
        )
        layout.addWidget(self.admin_banner)

        control = Card()
        control.body.addWidget(label("相机端加载器（只需安装一次）", "sectionTitle"))
        control.body.addWidget(label(
            "这里复用的是上游仓库的 install_persistent_entry.py / 官方桌面工作器。"
            "安装成功后，更新拓展插件只需要替换 SD 卡上的文件，无需再次写入相机。",
            "sectionSub", wrap=True,
        ))
        risk = QFrame()
        risk.setObjectName("dangerPanel")
        rl = QVBoxLayout(risk)
        rl.setContentsMargins(14, 12, 14, 12)
        rl.setSpacing(5)
        rl.addWidget(label("高风险操作 · 仅限 A7R3（ILCE-7RM3）固件 v3.10", "panelTitle", wrap=True))
        rl.addWidget(label(
            "• 写入 /etc/A7R3PRE.SO 与 /etc/ld.so.preload，并备份后清零 /dev/nflasha5 前 64 字节。\n"
            "• 自动备份 nflasha10、做 RAM-only 自检、写入后回读 MD5；任一步失败即中止写入。\n"
            "• 存在变砖、数据丢失、失去保固的风险；需要电量 50% 以上，过程保持 USB 稳定。\n"
            "• 旧工作区记录过清零 WBI 头后出现冷启动异常；本应用未在真机复测该步骤，请自行评估。\n"
            "• 本工具不会自动写入相机：必须先完成勾选风险 + 输入指定确认词，才会启动写入。",
            "panelText", wrap=True,
        ))
        control.body.addWidget(risk)

        buttons = QHBoxLayout()
        buttons.setContentsMargins(0, 4, 0, 0)
        buttons.setSpacing(9)
        self.btn_camera_check = QPushButton("只读检查状态")
        self.btn_camera_check.setObjectName("secondaryButton")
        self.btn_camera_check.setCursor(Qt.CursorShape.PointingHandCursor)
        self.btn_camera_check.clicked.connect(self.camera_check)
        buttons.addWidget(self.btn_camera_check)

        self.btn_camera_install = QPushButton("写入 / 升级相机入口")
        self.btn_camera_install.setObjectName("warningButton")
        self.btn_camera_install.setCursor(Qt.CursorShape.PointingHandCursor)
        self.btn_camera_install.clicked.connect(self.camera_install)
        buttons.addWidget(self.btn_camera_install)

        self.btn_camera_restore = QPushButton("一键回滚相机入口")
        self.btn_camera_restore.setObjectName("secondaryButton")
        self.btn_camera_restore.setCursor(Qt.CursorShape.PointingHandCursor)
        self.btn_camera_restore.clicked.connect(self.camera_restore)
        buttons.addWidget(self.btn_camera_restore)
        buttons.addStretch(1)
        control.body.addLayout(buttons)

        self.camera_progress = InlineProgress()
        control.body.addWidget(self.camera_progress)
        self.camera_summary = label("", "mono", wrap=True)
        self.camera_summary.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.camera_summary.hide()
        summary_panel = QFrame()
        summary_panel.setObjectName("neutralPanel")
        spl = QVBoxLayout(summary_panel)
        spl.setContentsMargins(14, 10, 14, 10)
        spl.setSpacing(4)
        spl.addWidget(label("相机当前入口状态（来自上一次只读检查）", "panelTitle"))
        spl.addWidget(self.camera_summary)
        self.camera_summary_panel = summary_panel
        summary_panel.hide()
        control.body.addWidget(summary_panel)
        layout.addWidget(control)

        log_card = Card()
        log_head = QHBoxLayout()
        log_head.setContentsMargins(0, 0, 0, 0)
        log_col = QVBoxLayout()
        log_col.setContentsMargins(0, 0, 0, 0)
        log_col.setSpacing(2)
        log_col.addWidget(label("相机操作日志", "sectionTitle"))
        log_col.addWidget(label("工作器输出会实时显示在这里；失败时请保留日志。", "sectionSub"))
        log_head.addLayout(log_col, 1)
        clear_btn = QPushButton("清空日志")
        clear_btn.setObjectName("linkButton")
        clear_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        clear_btn.clicked.connect(self._clear_camera_log)
        log_head.addWidget(clear_btn, 0, Qt.AlignmentFlag.AlignTop)
        log_card.body.addLayout(log_head)
        self.camera_log = LogBox(min_height=220)
        log_card.body.addWidget(self.camera_log)
        layout.addWidget(log_card)

        layout.addWidget(Banner(
            "neutral", "安装完成后怎么用",
            "彻底冷重启相机（拔插电池，或关机后重新开机）→ MENU → 设置 → 第 7 页点击「一键注入」→ "
            "屏幕出现 EXT LOADED → 按 MENU 进入第 7 大类。之后每次重启，只需重复“点一键注入”这一步。",
        ))
        layout.addStretch(1)
        return scroll

    # ------------------------------------------------------------- BACKUPS
    def _build_backups_page(self) -> QWidget:
        scroll, layout = self._new_page()
        layout.addWidget(self._header(
            "备份与回滚",
            "每次真正写入 SD 卡前，本工具都会把将被替换的文件备份到电脑。这里可以把某次写入撤销回原状。",
        ))

        target_card = Card(margins=(16, 12, 16, 12), spacing=8)
        trow = QHBoxLayout()
        trow.setContentsMargins(0, 0, 0, 0)
        trow.setSpacing(10)
        trow.addWidget(label("回滚目标存储卡", "sectionTitle"))
        self.backup_drive_combo = QComboBox()
        self.backup_drive_combo.setSizeAdjustPolicy(QComboBox.SizeAdjustPolicy.AdjustToMinimumContentsLengthWithIcon)
        self.backup_drive_combo.setMinimumContentsLength(26)
        self.backup_drive_combo.currentIndexChanged.connect(self._update_rollback_button)
        trow.addWidget(self.backup_drive_combo, 1)
        re_btn = QPushButton("刷新")
        re_btn.setObjectName("secondaryButton")
        re_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        re_btn.clicked.connect(self.refresh_backups)
        trow.addWidget(re_btn)
        target_card.body.addLayout(trow)
        target_card.body.addWidget(label(
            "回滚前请确认组合框里是刚才那张卡。卷序列号不同时，本应用会先提示；不会自动跨卡恢复。"
            "部分相机直连时卷序列号为 0（设备未提供），此时无法自动识别是否换卡，必须自行核对盘符。",
            "tiny", wrap=True,
        ))
        layout.addWidget(target_card)

        main_row = QHBoxLayout()
        main_row.setContentsMargins(0, 0, 0, 0)
        main_row.setSpacing(14)

        left_card = Card()
        left_card.body.addWidget(label("写入备份记录", "sectionTitle"))
        self.backup_count_label = label("", "sectionSub")
        left_card.body.addWidget(self.backup_count_label)
        self.backup_table = QTableWidget()
        self.backup_table.setColumnCount(4)
        self.backup_table.setHorizontalHeaderLabels(["创建时间", "目标卡", "写入", "状态"])
        self.backup_table.verticalHeader().setVisible(False)
        self.backup_table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.backup_table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        self.backup_table.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)
        self.backup_table.setShowGrid(False)
        self.backup_table.setAlternatingRowColors(True)
        self.backup_table.horizontalHeader().setSectionResizeMode(0, QHeaderView.ResizeMode.Fixed)
        self.backup_table.horizontalHeader().setSectionResizeMode(1, QHeaderView.ResizeMode.Stretch)
        self.backup_table.horizontalHeader().setSectionResizeMode(2, QHeaderView.ResizeMode.Fixed)
        self.backup_table.horizontalHeader().setSectionResizeMode(3, QHeaderView.ResizeMode.Fixed)
        self.backup_table.setColumnWidth(0, 132)
        self.backup_table.setColumnWidth(2, 48)
        self.backup_table.setColumnWidth(3, 108)
        self.backup_table.verticalHeader().setDefaultSectionSize(38)
        self.backup_table.setMinimumHeight(260)
        self.backup_table.itemSelectionChanged.connect(self._on_backup_selection_changed)
        left_card.body.addWidget(self.backup_table)
        self.backup_log = LogBox(min_height=95)
        self.backup_log.setLineWrapMode(QPlainTextEdit.LineWrapMode.WidgetWidth)
        left_card.body.addWidget(self.backup_log)
        main_row.addWidget(left_card, 1)

        right_card = Card()
        right_card.setMinimumWidth(330)
        right_card.body.addWidget(label("备份详情", "sectionTitle"))
        self.backup_detail_title = label("从左侧选择一条备份", "valueLabel", wrap=True)
        right_card.body.addWidget(self.backup_detail_title)
        self.backup_detail_meta = label("这里会显示目标卡、资源版本、回滚文件和状态。", "sectionSub", wrap=True)
        self.backup_detail_meta.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        right_card.body.addWidget(self.backup_detail_meta)
        self.backup_entries = QPlainTextEdit()
        self.backup_entries.setReadOnly(True)
        self.backup_entries.setMaximumHeight(160)
        self.backup_entries.setLineWrapMode(QPlainTextEdit.LineWrapMode.NoWrap)
        right_card.body.addWidget(self.backup_entries)
        self.backup_result_label = label("", "dialogBody", wrap=True)
        self.backup_result_label.hide()
        right_card.body.addWidget(self.backup_result_label)
        self.rollback_btn = QPushButton("回滚所选备份到当前存储卡")
        self.rollback_btn.setObjectName("warningButton")
        self.rollback_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.rollback_btn.setEnabled(False)
        self.rollback_btn.clicked.connect(self.do_rollback)
        right_card.body.addWidget(self.rollback_btn)
        right_card.body.addWidget(label(
            "回滚 = 把本次写入新增的文件移除、被替换的文件恢复成写入前的副本。"
            "若受管理文件在写入后又被其他程序改动，本应用会拒绝整体回滚并指出冲突文件。",
            "tiny", wrap=True,
        ))
        main_row.addWidget(right_card, 1)
        layout.addLayout(main_row)
        layout.addStretch(1)
        return scroll

    # -------------------------------------------------------------- MANUAL
    def _build_manual_page(self) -> QWidget:
        scroll, layout = self._new_page()
        layout.addWidget(self._header("使用说明", "第一次使用先看这一页。一次讲清“能做什么、不会做什么、出问题怎么退”。"))
        self.manual_browser = QTextBrowser()
        self.manual_browser.setObjectName("manualBrowser")
        self.manual_browser.setOpenExternalLinks(True)
        self.manual_browser.setHtml(self._manual_html())
        self.manual_browser.setMinimumHeight(620)
        layout.addWidget(self.manual_browser, 1)
        return scroll

    def _manual_html(self) -> str:
        commit = html.escape(str(self.meta.get("upstream_commit_short", "unknown")))
        pack = html.escape(str(self.meta.get("sd_pack_commit", "")))
        repo = runtime.REPO_URL
        return f"""
<style>
h1 {{ font-size: 24px; color: #13213A; margin: 0 0 8px; }}
h2 {{ font-size: 17px; color: #16365E; margin-top: 24px; margin-bottom: 8px; }}
p, li {{ font-size: 13px; line-height: 160%; color: #33445E; }}
code {{ background: #EEF4FB; color: #184A87; padding: 1px 5px; border-radius: 4px; font-family: Consolas, monospace; }}
.note {{ background: #FFF6E5; border-left: 4px solid #D18A19; padding: 10px 12px; color: #6A4A16; }}
.ok {{ background: #EAF8F2; border-left: 4px solid #0D9F74; padding: 10px 12px; color: #0D5B45; }}
.warn {{ background: #FFF0F1; border-left: 4px solid #D83B43; padding: 10px 12px; color: #7D252B; }}
</style>
<h1>先记住三件事</h1>
<p style="color:#1761BF;font-size:12px;margin-bottom:12px;">应对版本 <b>0.4.2</b> · 修复「一键注入」对 v3.6.x 插件没反应：内置加载器 v1.2，把 1 MiB 的 <code>/tmp_bt</code> 自动扩到 16M · 修复相机入口固化 RAM 自检上传超时 · 整合上游桌面端图形界面（一键注入/状态诊断/快门音效/照片接收/LUT 工具）· 一级/二级分级菜单 · 内存注入插件自动最新 · 在线 LUT 全量同步与正确排序</p>
<p><b>1. SD 卡只负责“带文件”。</b>每次开机后加载到内存里的仍是拓展插件本体（<code>PLUGIN.SO</code> 等）。断电重启后旧的内存实例消失，SD 卡上的文件还在。</p>
<p><b>2. 不是开机自动执行。</b>相机里还需要安装一次约 13 KB 的通用入口加载器。装好后每次彻底冷启动，按 <b>MENU → 设置 → 第 7 页 → 一键注入</b>；看到 <b>EXT LOADED</b> 后，再按 MENU 进入第 7 大类「拓展菜单」。</p>
<p><b>3. 只支持 Sony A7R3（ILCE-7RM3）固件 v3.10。</b>其他机型、其他固件不要使用写相机入口的功能。</p>

<h2>标准流程</h2>
<ol>
<li><b>准备：</b>相机电池充足，把目标 SD 卡通过读卡器接入 Windows。关闭相机或在相机菜单中选“取出存储卡”后再拔卡。</li>
<li><b>写入 SD 卡：</b>「一键固化」页选择盘符 → 点「一键写入 SD 卡」→ 确认。程序先校验随包文件，再把会被替换的文件备份到电脑，逐文件原子写入并 SHA-256 校验。若写入失败，会自动回退本次改动。</li>
<li><b>安装相机入口（只做一次）：</b>接好 USB 数据线，让相机进入可被识别的状态，打开「相机入口」页，点「以管理员身份重启」；回来先点「只读检查状态」，确认无误后再点「写入 / 升级相机入口」。需要勾选风险确认并输入指定确认词，才会真正写入。</li>
<li><b>验证：</b>安装成功后彻底冷重启相机（拔插电池或重新开机）→ 插入 SD 卡 → 设置第 7 页 → 「一键注入」→ 屏幕出现 <b>EXT LOADED</b>。</li>
<li><b>以后升级：</b>只需在 Windows 固化器里重新写入 SD 卡（旧文件会被备份）。入口加载器不锁定插件哈希，日常升级不用再次写相机。</li>
</ol>
<p class="ok"><b>自动更新：</b>默认启动时检查 GitHub main 并更新本应用私有的上游仓库副本，同时检查上游 Releases 的内存注入插件版本。更新会用 Git blob / SHA-256 校验下载文件，失败自动回退；不会自动写 SD 卡，也不会连接相机。可在「资源包」页关闭启动时自动更新，离线时仍使用当前版本。<b>新的 SD 资源需要你再次点击写入才会生效。</b></p>

<h2>内存注入插件版本（上游 Releases）</h2>
<p>「资源包」页的「内存注入插件版本（上游 Releases）」卡片可以查看并选择上游各版本的内存注入主插件（<code>PLUGIN.SO</code>）。随包内置的是构建时的最新稳定版（当前 v3.6.1）；联网检查到上游更新稳定版时会自动更新到最新，离线时沿用上次联网成功的最新版。也可以在下拉列表中选择其他版本并点「应用所选版本」。</p>
<ul>
<li>随包内置当前最新稳定版 <b>v3.6.1</b>（正式 Release 资产：<code>PLUGIN.SO</code> 1,086,500 B、<code>FL4.KO</code> 47,272 B；并保留内置 LUT 等配套文件）。</li>
<li>联网（启动自动检查或手动检查）时，检测到高于当前版本的稳定版，会下载校验并自动更新到应用私有副本；即使之前手动选择过旧版本，联网检查也会回到最新的稳定版。</li>
<li>离线时使用上次联网成功更新并缓存的最新版（首次离线则使用随包内置的最新稳定版）。</li>
<li>手动在列表中选择并点「应用所选版本」可临时切换用于当前/离线使用；下次联网检查仍会自动更新到最新稳定版。</li>
<li>切换版本只会更新应用私有副本，<b>仍需到「一键固化」页写入 SD 卡后才会生效</b>。下载会校验上游 GitHub Release 提供的大小、SHA-256 摘要和 ARM ELF 架构；失败时保留当前版本。</li>
</ul>

<h2>写入 SD 卡时，工具会动什么？</h2>
<ul>
<li>只处理清单里的 {len(self.payload['files'])} 个文件：<code>A7R3EXT/</code> 下的插件/模块/载荷，以及内置的 <code>LUT/default-18.bin</code>、<code>LUT/a7r3-log-rec709.zplook</code>。不随包、不管理任何自定义/私有 LUT。</li>
<li><b>不会</b>格式化存储卡，不会删除照片、视频、其他 LUT、<code>A7R3EXT/CONFIG.CFG</code>、<code>DCAL.CFG</code>、<code>DEXP_IDX.TXT</code>、<code>SHUTTER_SFX/</code> 或 <code>GYRO/</code>。</li>
<li>写入前备份的是“本次会被新增/替换的文件”；回滚时只处理这些文件。不会把整张照片卡复制到电脑。</li>
<li>如果某个受管理文件在备份后被别的程序改了，回滚会在动手前指出冲突并停止；不会静默覆盖。</li>
<li>写入完成后，在 Windows 任务栏“安全删除硬件并弹出媒体”再拔卡；回到相机后再开机或插卡。</li>
</ul>

<h2>写入相机入口：风险与回滚</h2>
<div class="warn">
<b>这是唯一会写相机闪存的一步，不能当成普通“拷贝文件”。</b>存在变砖、数据丢失、失去官方保修的风险。
仅支持 A7R3 v3.10；请保证电量 50% 以上、USB 线与接口稳定。不要在写入时断电、拔线、强行关机。
</div>
<ul>
<li>程序使用上游 <code>tools/install_persistent_entry.py</code>：自动做 nflasha10 备份、RAM-only 预加载自检、原子写入与 MD5 回读；任一步自检失败就中止，不会继续写。</li>
<li>还会备份并清零 <code>/dev/nflasha5</code> 前 64 字节，防止 WBI 热启动快照跳过 <code>ld.so.preload</code>。只写前 64 字节，不动整个分区。</li>
<li>旧工作区有一份当时的记录，提到清零 WBI 头后相机切 USB 服务模式时 Linux 启动变慢、连一键注入都失败。上游最新指南称该流程已在实机验证。本应用已用真实 ILCE-7RM3 做过<b>只读</b>提取与状态检查（真实固件生成的 DUALHUD 载荷与随包完全一致），但<b>没有在真机上执行入口写入或清零 WBI</b>；如果你对相机当前状态没把握，请先不要写入。</li>
<li><b>一键回滚相机入口：</b>以管理员身份打开「相机入口」页，点击「一键回滚相机入口」，按提示勾选风险并输入 <code>确认回滚</code>，再点一次确认按钮。它会删除 <code>/etc/ld.so.preload</code> 与 <code>/etc/A7R3PRE.SO</code> 并需要冷重启；<b>不会把 nflasha5 前 64 字节恢复成旧值</b>，保持冷启动全零状态。不会改动 SD 卡照片、配置或插件。若相机已经无法启动或无法进服务模式，软件回滚无法保证可用。</li>
</ul>

<h2>备份与回滚</h2>
<p>电脑端备份存放在 <code>%LOCALAPPDATA%\\A7R3SDTool\\backups\\</code>，每条写入一个子目录（含 manifest 和旧文件副本）。相机端备份在 <code>%LOCALAPPDATA%\\A7R3SDTool\\camera_dump\\</code>。可在「备份与回滚」页或「资源包」页直接打开目录。</p>
<p>回滚 SD 卡前先选对目标盘符。若当前卡的卷序列号与备份时不同，会弹窗二次询问，默认不会跨卡恢复。若之前写入被拔卡、断电等中断，重启应用后该备份会显示“可重试恢复”，点击回滚即可续跑；已经恢复到位的文件会被自动跳过。</p>
<p>注意：部分相机直连时卷序列号为 0（设备未提供）。此时无法自动识别是否换卡，回滚前必须自行核对盘符；应用不会靠一个无效序列号假装能区分卡片。</p>

<h2>自动更新细节</h2>
<ul>
<li>默认在启动约 1 秒后自动检查 GitHub main，并自动下载、校验、应用允许更新的仓库文件；也可以在「资源包」页点「检查并更新仓库」，或取消勾选关闭启动自动更新。</li>
<li>每次检查还会读取 GitHub Releases 版本列表：随包默认内置最新稳定版（当前 <b>v3.6.1</b>）；联网时检测到更高稳定版会自动切换为最新版，离线时使用上次联网成功的最新版。</li>
<li>main 分支的自动更新只会更新工具与基础资源；重建资源清单后仍会按当前选定的 Release 版本重新应用内存注入主插件，不会直接采用 main 分支未发布的插件构建。若重新应用失败，会连同本次 main 更新一起回滚。</li>
<li>只更新应用私有目录 <code>%LOCALAPPDATA%\\A7R3SDTool\\upstream\\</code>，不改程序安装目录或打包内容；先全部下载并验证 Git blob SHA，再进入替换阶段，任何一步失败都会恢复旧文件与旧资源清单。</li>
<li>每次更新保留最多 6 份本地备份；只接受保守白名单（SD 资源、预编译文件、相机工具/驱动辅助程序等），不会下载并执行任意仓库脚本。</li>
<li>只会替换上游内置 LUT，并保留已校正的 SD 卡使用说明；不会随包携带任何私有/自定义 LUT，也不会拿上游同名文件覆盖你卡上的自定义 LUT。</li>
<li>自动更新不检查相机，也不自动写 SD 卡：资源更新完成后仍需你在「一键固化」页选择卡并确认写入，才会把新版本带到卡片上。</li>
</ul>

<h2>常见问题</h2>
<p><b>Q：为什么选了盘，按钮还是灰的？</b><br>A：先看预览区域是否有红色错误。常见原因是：目标盘空间不足、<code>A7R3EXT</code> 或某个目标文件变成了同名文件夹、随包资源校验失败。修正后再点「刷新磁盘」。</p>
<p><b>Q：为什么“本地磁盘”默认不显示？</b><br>A：Windows 读卡器一般显示为可移动磁盘，但部分会显示为本地磁盘。为降低选错系统的风险，默认隐藏；勾选“显示本地磁盘 / 读卡器”后可以选，但写入前必须再勾选确认，且系统盘 C: 永远不可选。</p>
<p><b>Q：为什么相机按钮是灰的？</b><br>A：相机操作需要管理员权限。点「以管理员身份重启」并在 UAC 提示中点“是”，应用重开后会回到本页。仅准备 SD 卡不需要管理员。</p>
<p><b>Q：一定要写相机入口吗？</b><br>A：如果相机里已经装过新版通用入口加载器，直接写卡即可。没装过，仅复制 SD 卡不会有“一键注入”入口。本应用只读检查可以帮你确认入口文件是否已就绪。</p>
<p><b>Q：能在没装 Python 的电脑上用吗？</b><br>A：可以。发布版是单文件 EXE，运行所需全部内容已打包；不需要安装 Python，也不需要联网。</p>
<p><b>Q：自动更新失败会影响现有功能吗？</b><br>A：不会。下载前先验证哈希，应用阶段失败会回滚，失败时继续使用当前已验证的版本；离线时也可以关闭自动更新继续使用。</p>
<p><b>Q：为什么更新了仓库资源，SD 卡里还是旧版本？</b><br>A：这是有意设计。自动更新只更新应用本地副本；只有再次点击「一键写入 SD 卡」并确认后，新资源才会写入卡片。</p>

<h2>自动错误上报</h2>
<p>当应用遇到未捕获异常、相机操作失败、SD 卡写入/回滚失败、LUT 转换失败或更新失败等错误时，会自动把排查信息上传到 LUT 仓库后台的「错误上报」，方便管理员定位问题。</p>
<ul>
<li><b>上传内容：</b>错误信息与 traceback、最近运行日志；应用与运行时版本；电脑设备信息（Windows 名称/版本/构建号/版本类型/架构、计算机名、电脑厂商/型号、CPU/核心数、内存、系统盘剩余空间、屏幕分辨率/缩放、语言/时区、是否管理员）；相机设备信息（型号、固件版本、build、能读取时的相机序列号、USB PID/模式、驱动、是否连接）；SD 卡上下文；以及由服务端在接收上报时记录的客户端 IP。</li>
<li><b>不会上传：</b>照片/视频、LUT 文件内容、账号密码、token/sharecode、Wi‑Fi 密码、电脑硬件序列号、MAC 地址、屏幕截图、键盘输入。</li>
<li>路径中的 Windows 用户名、URL 中的 sharecode/token 在上传前自动脱敏。</li>
<li>上报在后台异步进行，失败会保留本地队列并在下次启动重试，不影响正常使用；仅管理员能在 LUT 仓库后台查看。</li>
<li><b>关闭方式：</b>在「资源包」页取消勾选「出错时自动上传错误日志与设备信息」。关闭后只写本地日志，不上传。</li>
</ul>

<h2>本次打包与更新说明</h2>
<ul>
<li>上游仓库：<a href="{repo}">{repo}</a>，当前使用的 main 提交为 <code>{commit}</code>；若已应用自动更新，以页面显示为准。</li>
<li>随包基线来自上游最近一次同步的 <code>{pack or '未知'}</code>。上游新增源码功能与预编译二进制并不总是同一提交；自动更新只按上游实际发布的文件同步，不会把源码改动误报为二进制已有新功能。</li>
<li>旧工作区的私有自定义 LUT 已按要求移除，不随应用、发布包或官网分发；旧仓库与旧 SD 实验包保存在本地 <code>backup/\\</code>（不随包分发）。当前随包资源仅含上游内置 LUT。</li>
<li>0.2.0 使用连接的 ILCE-7RM3（build 37113_08.2019110603）完成只读验证：提取 12 MB 的 nflasha10、nflasha5 头部与真实 viewStlrec.uxc；由真实 UXC 生成的 DUALHUD.BIN / DUALHUD2.BIN 与应用随包文件逐字节一致；冻结工作器在真机上成功完成只读状态检查。提取资源仅留在本地虚拟环境，不随应用分发。</li>
<li>真实相机上的入口写入/清零 WBI/一键回滚仍属于风险操作，本版本没有在真机上执行；SD 卡的写入、校验、备份、自动回退和中断恢复均已用真实卡片数据的本地镜像与自动测试验证。</li>
</ul>
<p style="color:#7C8CA2;font-size:12px;margin-top:20px;">本应用是独立封装，不修改开源项目许可证；上游适用 GPL-3.0。请同时阅读项目仓库的 DISCLAIMER.md 与操作手册。</p>
"""

    # --------------------------------------------------------------- utils
    def _open_url(self, url: str) -> None:
        QDesktopServices.openUrl(QUrl(url))

    def _open_local(self, path: Path, *, create: bool = False) -> None:
        try:
            if create:
                path.mkdir(parents=True, exist_ok=True)
            if path.exists():
                QDesktopServices.openUrl(QUrl.fromLocalFile(str(path)))
            else:
                QMessageBox.information(self, "目录尚不存在", f"还没有生成：{path}")
        except Exception as exc:
            QMessageBox.warning(self, "无法打开目录", str(exc))

    def _full_log(self, text: str) -> str:
        return f"[{runtime.APP_NAME} {runtime.APP_VERSION}] {text}"

    def _append_activity_plain(self, text: str) -> None:
        log.info(text)
        self.activity_log.append_line(text)

    # ------------------------------------------------------------- settings
    def _load_settings(self) -> None:
        if self.test_mode:
            return
        try:
            self.auto_update_enabled = self.settings.value("autoUpdate", True, bool)
        except Exception:
            self.auto_update_enabled = True
        try:
            self.error_report_enabled = self.settings.value("errorReportEnabled", True, bool)
        except Exception:
            self.error_report_enabled = True
        geometry = self.settings.value("windowGeometry")
        if geometry is not None:
            try:
                self.restoreGeometry(geometry)
            except Exception:
                pass
        try:
            self.show_all_drives = self.settings.value("showAllDrives", False, bool)
        except Exception:
            self.show_all_drives = False
        last_root = self.settings.value("lastRoot", "", str)
        self.selected_root = last_root if last_root else None
        if hasattr(self, "error_report_cb"):
            self.error_report_cb.blockSignals(True)
            self.error_report_cb.setChecked(bool(self.error_report_enabled))
            self.error_report_cb.blockSignals(False)

    def _save_settings(self) -> None:
        if self.test_mode:
            return
        try:
            self.settings.setValue("windowGeometry", self.saveGeometry())
            self.settings.setValue("showAllDrives", self.show_all_drives)
            self.settings.setValue("lastRoot", self.selected_root or "")
            self.settings.setValue("autoUpdate", self.auto_update_enabled)
            self.settings.setValue("errorReportEnabled", self.error_report_enabled)
        except Exception:
            pass

    # ------------------------------------------------------- upstream updater
    def _reset_update_status_for_current_state(self) -> None:
        if self._overlay_error:
            self.update_status_kind = "warning"
            self.update_status_title = "更新初始化失败"
            self.update_status_detail = self._overlay_error
        elif self.meta.get("auto_updated"):
            self.update_status_kind = "success"
            self.update_status_title = "已应用上游更新"
            self.update_status_detail = (
                f"当前使用已自动更新的上游资源 main@{self.meta.get('upstream_commit_short', 'unknown')}。"
                "新的 SD 资源会在下次写入存储卡时生效。"
            )
        elif self.auto_update_enabled and not self.test_mode:
            self.update_status_kind = "neutral"
            self.update_status_title = "等待自动检查"
            self.update_status_detail = (
                "启动后会自动检查并更新 GitHub main 的资源，并按 Releases 检查内存注入插件版本"
            "（随包默认最新稳定版 v3.6.1；联网自动更新到最新，离线沿用上次联网版本）；只修改应用私有副本，不会自动写卡或连接相机。"
            )
        else:
            self.update_status_kind = "neutral"
            self.update_status_title = "等待检查"
            self.update_status_detail = (
                "点击「检查并更新仓库」可手动检查；自动更新关闭不影响离线使用当前版本。"
            )

    def _refresh_meta_ui(self) -> None:
        """Refresh labels + built-in manual after the active meta changed."""
        self.meta = self.updater.effective_meta(self.bundled_meta)
        short = self.meta.get("upstream_commit_short", "unknown")
        auto_updated = bool(self.meta.get("auto_updated"))
        mp = self.meta.get("memory_plugin_version") or "未知"
        if hasattr(self, "sidebar_version_label"):
            self.sidebar_version_label.setText(f"插件 v{mp}")
            self.sidebar_res_label.setText(
                f"应用 v{runtime.APP_VERSION} · " + ("上游已自动更新" if auto_updated else "随包资源")
            )
            if auto_updated:
                meta_text = (
                    f"应用更新  {short}\n"
                    f"{self.meta.get('payload_files', 0)} 个文件 · {fmt_size(self.meta.get('payload_total_bytes', 0))}"
                )
            else:
                sd_pack = str(self.meta.get("sd_pack_commit", "")).split(" · ")[-1] if self.meta.get("sd_pack_commit") else ""
                meta_text = (
                    f"资源同步  {sd_pack}\n"
                    f"{self.meta.get('payload_files', 0)} 个文件 · {fmt_size(self.meta.get('payload_total_bytes', 0))}"
                )
            self.sidebar_meta_label.setText(meta_text)
        labels = getattr(self, "resource_summary_values", None)
        if labels and len(labels) >= 3:
            labels[0].setText(f"v{mp}")
            labels[1].setText(f"main@{short}")
            labels[2].setText(f"{self.meta.get('loader_size', 0):,} B")
        if hasattr(self, "files_card_sub"):
            self.files_card_sub.setText(
                f"{len(self.payload['files'])} 个文件 · 共 {fmt_size(self.payload['total_size'])} · 所有文件的 SHA-256 均已验证"
            )
        if hasattr(self, "manual_browser"):
            self.manual_browser.setHtml(self._manual_html())
        self._refresh_release_current_label()
        self._refresh_update_card()

    def _refresh_update_card(self) -> None:
        if not hasattr(self, "update_pill"):
            return
        self.update_pill.setText(self.update_status_title)
        self.update_pill.set_kind(self.update_status_kind)
        mp = self.meta.get("memory_plugin_version") or "?"
        mp_tag = self.meta.get("memory_plugin_tag") or f"v{mp}"
        self.update_current_label.setText(
            f"当前使用：内存注入插件 v{mp}（上游 Release {mp_tag}）· "
            f"main@{self.meta.get('upstream_commit_short', 'unknown')} · {self.meta.get('payload_files', 0)} 个文件 · "
            f"{fmt_size(self.meta.get('payload_total_bytes', 0))}"
        )
        self.update_detail_label.setText(self.update_status_detail)
        self.auto_update_cb.blockSignals(True)
        self.auto_update_cb.setChecked(bool(self.auto_update_enabled))
        self.auto_update_cb.blockSignals(False)
        self.auto_update_cb.setEnabled(not self.update_busy)
        self.update_btn.setEnabled(not self._update_in_progress())
        self.update_btn.setText("更新中…" if self.update_busy else "检查并更新仓库")
        self._refresh_release_buttons()

    def _update_in_progress(self) -> bool:
        return bool(
            self.update_busy
            or (self.update_thread is not None and self.update_thread.isRunning())
            or self.release_busy
            or (self.release_thread is not None and self.release_thread.isRunning())
        )

    def _blocked_by_update(self, action: str) -> bool:
        if self._update_in_progress():
            QMessageBox.information(
                self, "上游资源正在更新",
                f"上游仓库资源正在后台校验/更新，请等待几秒完成后再{action}。"
                "更新只修改应用私有副本；不会自动写入 SD 卡或相机。",
            )
            return True
        return False

    def _on_auto_update_toggled(self, checked: bool) -> None:
        if self.update_busy:
            return
        self.auto_update_enabled = bool(checked)
        self._save_settings()
        self._reset_update_status_for_current_state()
        self._refresh_update_card()
        if (checked and not self.test_mode and not self._overlay_error
                and not os.environ.get("A7R3_SD_DISABLE_UPDATE")):
            QTimer.singleShot(300, lambda: self.start_update(auto=False))

    def _on_error_report_toggled(self, checked: bool) -> None:
        self.error_report_enabled = bool(checked)
        error_report.set_enabled(self.error_report_enabled)
        self._save_settings()
        if hasattr(self, "activity_log"):
            self.activity_log.append_line(
                "[错误上报] 已" + ("开启" if self.error_report_enabled else "关闭")
                + "自动上传错误日志与设备信息"
            )

    @staticmethod
    def _tail_ui_text(text: Any, max_lines: int = 120) -> str:
        try:
            return "\n".join(str(text or "").splitlines()[-max_lines:])
        except Exception:
            return ""

    def _report_error(self, kind: str, message: str, *, component: str,
                      severity: str = "error", stage: str = "", code: str = "",
                      exc_type: str = "", traceback_text: str = "",
                      user_facing_title: str = "", extra_log: str = "",
                      context: dict[str, Any] | None = None) -> None:
        """Best-effort automatic error report; never raises into UI flow."""
        try:
            meta = self.meta if isinstance(getattr(self, "meta", None), dict) else {}
            merged: dict[str, Any] = {
                "view": str(getattr(self, "current_view", "") or ""),
                "memory_plugin_version": str(meta.get("memory_plugin_version") or ""),
                "upstream": {
                    "main_commit": str(meta.get("upstream_commit_short") or ""),
                    "last_error": str(meta.get("upstream_last_error") or ""),
                },
            }
            if isinstance(context, dict):
                merged.update(context)
            error_report.report_error(
                kind, message, component=component, severity=severity, stage=stage,
                code=code, exc_type=exc_type, traceback_text=traceback_text,
                user_facing_title=user_facing_title or message,
                extra_log=extra_log, context=merged,
            )
        except Exception:
            log.warning("error report submit failed", exc_info=True)

    def start_update(self, auto: bool = False) -> None:
        if self._update_in_progress():
            return
        if auto:
            if self.test_mode or os.environ.get("A7R3_SD_DISABLE_UPDATE") or not self.auto_update_enabled:
                return
        if (self.sd_thread is not None and self.sd_thread.isRunning()) or \
                (self.rollback_thread is not None and self.rollback_thread.isRunning()) or \
                self.camera_busy:
            if not auto:
                QMessageBox.information(
                    self, "请稍候",
                    "存储卡写入/回滚或相机操作正在进行，完成后再检查上游更新，避免并发替换资源。",
                )
            return
        self._update_last_manual = not auto
        self.update_busy = True
        self.update_status_kind = "info"
        self.update_status_title = "正在检查并更新…"
        self.update_status_detail = (
            "正在连接 GitHub main 校验资源，并检查上游内存注入插件 Releases；"
            "检测到更高稳定版会更新到应用私有副本；失败会保留当前版本。"
        )
        self.update_progress.start(0, "正在检查上游仓库…")
        self._refresh_update_card()
        thread = UpstreamUpdateThread(self.updater, force=not auto,
                                      release_manager=self.release_manager)
        self.update_thread = thread
        thread.log.connect(self._on_update_log)
        thread.succeeded.connect(self._on_update_done)
        thread.failed.connect(self._on_update_failed)
        thread.finished.connect(self._on_update_thread_finished)
        thread.start()

    def _on_update_log(self, line: str) -> None:
        log.info("[upstream-update] %s", line)
        if hasattr(self, "activity_log"):
            self.activity_log.append_line(line)
        self.update_status_detail = line
        self.update_progress.update_progress(0, 0, line)
        self._refresh_update_card()

    def _on_update_done(self, result: dict[str, Any]) -> None:
        self.update_busy = False
        self.update_progress.hide()
        rel = result.get("release") or {}
        main_updated = bool(result.get("updated"))
        rel_updated = bool(rel.get("updated"))
        if self.release_manager is not None:
            try:
                self.release_catalog = self.release_manager.catalog(allow_network=False)
            except Exception:
                pass
        if main_updated or rel_updated:
            n = len(result.get("files") or [])
            self.update_status_kind = "success"
            if rel_updated:
                self.update_status_title = "已更新内存注入插件"
            else:
                self.update_status_title = "已更新上游资源"
            parts: list[str] = []
            if main_updated:
                parts.append(f"已从 GitHub main@{result.get('short', '?')} 更新 {n} 个仓库文件")
            if rel_updated:
                parts.append(
                    f"内存注入插件已自动更新到 v{rel.get('to_version')}（上游 Release {rel.get('tag')}）"
                )
            elif rel.get("message"):
                parts.append(str(rel.get("message")))
            self.update_status_detail = (
                "；".join(parts) + "。新的 SD 卡片将在下次写入时生效；相机与存储卡均未被自动改动。"
            )
            self._reload_active_payload()
            if hasattr(self, "activity_log"):
                if rel_updated:
                    self.activity_log.append_line(
                        f"内存注入插件已自动更新到 v{rel.get('to_version')}（上游 Release {rel.get('tag')}）。"
                    )
                if main_updated:
                    self.activity_log.append_line(f"上游资源已更新到 main@{result.get('short')}，共 {n} 个文件。")
        else:
            auto_error = str(rel.get("auto_error") or "")
            if auto_error:
                self.update_status_kind = "warning"
                self.update_status_title = "上游工具已检查 · 内存插件更新未完成"
            else:
                self.update_status_kind = "success"
                self.update_status_title = "已是最新"
            src = "（1 小时内缓存结果）" if result.get("from_cache") else ""
            detail = f"GitHub main@{result.get('short', '?')} 已检查：可更新的资源文件没有变化。{src}"
            if rel.get("message"):
                detail += f" 版本：{rel.get('message')}。"
            if rel.get("catalog_error"):
                detail += f"（{rel.get('catalog_error')}）"
            if auto_error:
                detail += f" 自动更新到新版失败：{auto_error}"
            self.update_status_detail = detail
            if hasattr(self, "activity_log"):
                self.activity_log.append_line(f"上游更新检查完成：main@{result.get('short')} 无需更新。")
                if rel.get("message"):
                    self.activity_log.append_line(f"[版本] {rel.get('message')}")
                if auto_error:
                    self.activity_log.append_line(f"[版本] 自动更新失败：{auto_error}")
            if rel.get("payload_changed"):
                self._reload_active_payload()
            else:
                self._refresh_meta_ui()
                if hasattr(self, "release_combo"):
                    self._populate_release_versions(
                        self.release_catalog,
                        select_version=str(self.meta.get("memory_plugin_version") or ""),
                    )

    def _on_update_failed(self, message: str) -> None:
        self.update_busy = False
        self.update_progress.hide()
        self.update_status_kind = "warning"
        self.update_status_title = "更新失败 · 保留当前版本"
        self.update_status_detail = message + "（当前版本仍可离线使用。）"
        log.warning("upstream update failed: %s", message)
        if hasattr(self, "activity_log"):
            self.activity_log.append_line(f"[更新失败，保留当前版本] {message}")
        if getattr(self, "_update_last_manual", False):
            self._report_error(
                "upstream_update_failed", message, component="upstream_updater", severity="warning",
                stage="upstream_update", exc_type="UpstreamUpdateError",
                user_facing_title="检查上游更新失败",
                extra_log=self._tail_ui_text(self.update_status_detail),
            )
        self._refresh_meta_ui()

    def _on_update_thread_finished(self) -> None:
        if self.update_thread is not None:
            self.update_thread.deleteLater()
        self.update_thread = None
        if self.update_busy:
            self.update_busy = False
            self.update_progress.hide()
            self.update_status_kind = "warning"
            self.update_status_title = "更新未完成"
            self.update_status_detail = "更新线程意外退出，当前版本保持可用。"
        self._refresh_update_card()

    def _reload_active_payload(self) -> bool:
        """Load the freshly updated overlay payload and reset SD readiness."""
        new_root = self.updater.active_payload_root()
        try:
            new_manager = SDCardManager(
                new_root, runtime.backup_root(),
                allow_test_targets=self.test_mode, test_target=self.test_target,
            )
            new_payload = new_manager.payload_info()
        except Exception as exc:
            self.update_status_kind = "warning"
            self.update_status_title = "更新后资源校验失败"
            self.update_status_detail = str(exc)
            log.warning("updated payload failed to load: %s", exc)
            self._refresh_update_card()
            return False
        self.payload_root = new_root
        self.manager = new_manager
        self.payload = new_payload
        self.sd_plan = None
        self.sd_ready = False
        self.planned_root = None
        self.sd_result_banner.hide()
        self.sd_next_btn.hide()
        self.sd_install_btn.setText("选择存储卡后继续")
        if hasattr(self, "files_table"):
            self._populate_files_table()
        self.refresh_drives(auto_select=False)
        self.refresh_backups()
        self._refresh_meta_ui()
        if hasattr(self, "release_combo"):
            try:
                self._populate_release_versions(
                    self.release_catalog,
                    select_version=str(self.meta.get("memory_plugin_version") or ""),
                )
            except Exception:
                pass
        return True

    # ------------------------------------------------- upstream desktop tools
    def _sidecar_log(self, log_box: LogBox | None, text: str) -> None:
        if log_box is None:
            return
        try:
            log_box.append_line(str(text))
        except Exception:
            pass

    def _start_sidecar(self, method: str, params: dict[str, Any] | None = None, *,
                       log_box: LogBox | None = None, on_done=None, on_failed=None,
                       on_step=None, timeout_ms: int | None = None) -> SidecarWorker:
        worker = SidecarWorker(self, timeout_ms=timeout_ms or 35 * 60 * 1000)
        self._sidecar_workers.append(worker)

        def drop() -> None:
            try:
                self._sidecar_workers.remove(worker)
            except ValueError:
                pass
            worker.deleteLater()

        def ok(result: dict) -> None:
            drop()
            if on_done is not None:
                on_done(result)

        def bad(message: str) -> None:
            drop()
            self._sidecar_log(log_box, f"[失败] {message}")
            if on_failed is not None:
                on_failed(message)

        worker.log.connect(lambda text: self._sidecar_log(log_box, text))
        if on_step is not None:
            worker.step.connect(on_step)
        worker.finished.connect(ok)
        worker.failed.connect(bad)
        worker.run(method, params or {}, timeout_ms=timeout_ms)
        return worker

    # ---------------------------------------------------------- 一键注入 page
    def _build_inject_page(self) -> QWidget:
        scroll, layout = self._new_page()
        layout.addWidget(self._header(
            "一键注入", "上游桌面端核心流程：环境检查、真机内存注入、驱动恢复与插件卸载。",
            Pill("内存注入 · 不写闪存", "info"),
        ))
        self.inject_camera_connected = False
        self.inject_env_ok = False
        self._inject_running = False

        status_card = Card()
        status_card.body.addWidget(label("准备状态", "sectionTitle"))
        self.inject_status_label = label("尚未检查。请先点「检查环境」，再连接相机后点「检测相机」。", "sectionSub", wrap=True)
        status_card.body.addWidget(self.inject_status_label)
        row = QHBoxLayout()
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(8)
        for text, slot in (
            ("检查环境", self._inject_check_env),
            ("检测相机（只读）", self._inject_probe_camera),
            ("查询运行状态", self._inject_query_status),
            ("演示流程（不连相机）", self._inject_demo),
        ):
            btn = QPushButton(text)
            btn.setObjectName("secondaryButton")
            btn.setCursor(Qt.CursorShape.PointingHandCursor)
            btn.clicked.connect(slot)
            row.addWidget(btn)
        row.addStretch(1)
        status_card.body.addLayout(row)
        layout.addWidget(status_card)

        maint = Card()
        maint.body.addWidget(label("驱动与插件维护", "sectionTitle"))
        maint.body.addWidget(label(
            "恢复驱动会把相机恢复为 Windows 原厂 USB 驱动；卸载插件只卸载相机内存中的拓展插件，无需重启相机。",
            "sectionSub", wrap=True))
        mrow = QHBoxLayout()
        mrow.setContentsMargins(0, 0, 0, 0)
        mrow.setSpacing(8)
        for text, slot in (("恢复驱动", self._inject_restore_driver), ("卸载插件", self._inject_quit_plugin)):
            btn = QPushButton(text)
            btn.setObjectName("secondaryButton")
            btn.setCursor(Qt.CursorShape.PointingHandCursor)
            btn.clicked.connect(slot)
            mrow.addWidget(btn)
        mrow.addStretch(1)
        maint.body.addLayout(mrow)
        layout.addWidget(maint)

        run_card = Card()
        run_card.body.addWidget(label("一键注入拓展菜单", "sectionTitle"))
        self.inject_restore_cb = QCheckBox("完成后还原驱动（不勾选则保持临时驱动，方便继续查询状态）")
        run_card.body.addWidget(self.inject_restore_cb)
        self.inject_run_btn = QPushButton("执行真机注入")
        self.inject_run_btn.setObjectName("primaryButton")
        self.inject_run_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.inject_run_btn.setFixedHeight(44)
        self.inject_run_btn.clicked.connect(self._inject_run)
        run_card.body.addWidget(self.inject_run_btn)
        self.inject_step_label = label("注入步骤尚未开始。", "sectionSub", wrap=True)
        run_card.body.addWidget(self.inject_step_label)
        self.inject_log = LogBox(min_height=190)
        run_card.body.addWidget(self.inject_log)
        layout.addWidget(run_card)
        layout.addStretch(1)
        return scroll

    def _inject_summary(self) -> None:
        parts = []
        parts.append("环境：已检查" if self.inject_env_ok else "环境：未检查/存在缺失项")
        parts.append("相机：已连接" if self.inject_camera_connected else "相机：未检测到连接")
        self.inject_status_label.setText("；".join(parts) + "。")

    def _inject_check_env(self) -> None:
        def done(result: dict) -> None:
            items = result.get("items") or []
            ok = sum(1 for i in items if i.get("ok"))
            missing = [str(i.get("name")) for i in items if not i.get("ok")]
            self.inject_env_ok = bool(items) and not missing
            text = f"环境检查：{ok}/{len(items)} 项通过。"
            if missing:
                text += " 未通过：" + "、".join(missing[:6]) + (" 等" if len(missing) > 6 else "")
            self.inject_status_label.setText(text)
        self._start_sidecar("check_env", {}, log_box=self.inject_log, on_done=done,
                            on_failed=lambda m: self.inject_status_label.setText("环境检查失败：" + m))

    def _inject_probe_camera(self) -> None:
        def done(result: dict) -> None:
            primary = result.get("primary") or {}
            self.inject_camera_connected = bool(result.get("connected"))
            if self.inject_camera_connected:
                mode = {"service": "服务模式", "msc": "大容量存储", "ptp": "PC Remote"}.get(
                    str(primary.get("mode") or ""), "未知模式")
                text = (f"检测到相机：{primary.get('friendly_name') or 'Sony 相机'} · {mode} · "
                        f"{primary.get('driver_label') or '未知驱动'}")
                if result.get("plugin_version"):
                    text += f" · 插件版本 {result.get('plugin_version')}"
                self.inject_status_label.setText(text)
            else:
                self.inject_status_label.setText("未检测到相机。请打开相机、用直连数据线连接，并将 USB 模式设为「大容量存储」。")
        self._start_sidecar("camera_probe", {}, log_box=self.inject_log, on_done=done, timeout_ms=60000)

    def _inject_query_status(self) -> None:
        def done(result: dict) -> None:
            parsed = result.get("parsed") or {}
            plugin = {"running": "运行中", "not_deployed": "未安装插件"}.get(str(parsed.get("plugin")), "未知")
            hooks = parsed.get("hooks") or {}
            active = sum(1 for v in hooks.values() if v)
            self.inject_status_label.setText(
                f"相机状态：{parsed.get('model') or '未读取到型号'}（{parsed.get('build') or '—'}）· "
                f"插件{plugin} · 已确认功能钩子 {active}/{len(hooks)} 个。")
        self._start_sidecar("status", {}, log_box=self.inject_log, on_done=done,
                            on_failed=lambda m: self.inject_status_label.setText("查询状态失败：" + m),
                            timeout_ms=10 * 60 * 1000)

    def _inject_demo(self) -> None:
        self.inject_step_label.setText("正在运行演示流程（不会连接相机）…")
        self._start_sidecar("demo", {}, log_box=self.inject_log,
                            on_done=lambda r: self.inject_step_label.setText("演示流程完成（未连接相机）。"),
                            on_failed=lambda m: self.inject_step_label.setText("演示流程失败：" + m))

    def _on_inject_step(self, data: dict) -> None:
        status = str(data.get("status") or "")
        idx = int(data.get("index") or 0) + 1
        if status == "active":
            self.inject_step_label.setText(f"正在执行第 {idx} 步…")
        elif status == "done":
            self.inject_step_label.setText(f"第 {idx} 步已完成。")

    def _inject_restore_driver(self) -> None:
        if QMessageBox.question(self, "恢复驱动", "即将卸载临时驱动并恢复 Windows 原生 USBSTOR 驱动。是否继续？",
                                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                                QMessageBox.StandardButton.No) != QMessageBox.StandardButton.Yes:
            return
        self._start_sidecar("restore_driver", {}, log_box=self.inject_log,
                            on_done=lambda r: self.inject_status_label.setText("驱动已恢复。"),
                            on_failed=lambda m: self.inject_status_label.setText("恢复驱动失败：" + m),
                            timeout_ms=5 * 60 * 1000)

    def _inject_quit_plugin(self) -> None:
        if QMessageBox.question(self, "卸载插件", "即将安全卸载相机内存中的拓展插件（无需重启相机）。是否继续？",
                                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                                QMessageBox.StandardButton.No) != QMessageBox.StandardButton.Yes:
            return
        self._start_sidecar("quit_plugin", {}, log_box=self.inject_log,
                            on_done=lambda r: self.inject_status_label.setText("已卸载相机内存中的插件。"),
                            on_failed=lambda m: self.inject_status_label.setText("卸载插件失败：" + m),
                            timeout_ms=10 * 60 * 1000)

    def _inject_run(self) -> None:
        if self._inject_running:
            return
        if not self.test_mode and not self._require_admin():
            return
        msg = ("即将对已连接的相机执行真机注入：此过程会临时切换 USB 驱动并进入服务模式。\n\n"
               "请逐项确认：相机型号为 ILCE-7RM3 且固件为 v3.10、电量充足、使用直连数据线（不要经扩展坞）、"
               "USB 连接模式为「大容量存储」；注入过程中请保持相机开机，不要断开数据线。")
        if QMessageBox.question(self, "确认真机注入", msg,
                                QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                                QMessageBox.StandardButton.No) != QMessageBox.StandardButton.Yes:
            return
        self._inject_running = True
        self.inject_run_btn.setEnabled(False)
        self.inject_run_btn.setText("注入进行中，请勿断开数据线…")
        self.inject_step_label.setText("正在启动注入流程…")
        params = {"keep_driver": not self.inject_restore_cb.isChecked()}

        def finish(result: dict | None, error: str = "") -> None:
            self._inject_running = False
            self.inject_run_btn.setEnabled(True)
            self.inject_run_btn.setText("执行真机注入")
            if error:
                self.inject_step_label.setText("注入失败：" + error)
            else:
                self.inject_step_label.setText("一键注入流程已完成。请到「状态诊断」确认插件运行状态。")

        self._start_sidecar(
            "one_click", params, log_box=self.inject_log, on_done=finish,
            on_failed=lambda m: finish(None, m), on_step=self._on_inject_step,
            timeout_ms=35 * 60 * 1000)

    # ---------------------------------------------------------- 状态诊断 page
    def _build_status_page(self) -> QWidget:
        scroll, layout = self._new_page()
        layout.addWidget(self._header(
            "状态诊断", "集中查看电脑环境、相机连接与运行状态、滤镜模块加载情况。",
            Pill("只读检查", "info"),
        ))
        env_card = Card()
        env_head = QHBoxLayout()
        env_head.setContentsMargins(0, 0, 0, 0)
        env_head.addWidget(label("电脑环境检查", "sectionTitle"))
        env_head.addStretch(1)
        env_btn = QPushButton("重新检查环境")
        env_btn.setObjectName("secondaryButton")
        env_btn.clicked.connect(self._status_check_env)
        env_head.addWidget(env_btn)
        env_card.body.addLayout(env_head)
        self.status_env_label = label("尚未检查。", "sectionSub", wrap=True)
        env_card.body.addWidget(self.status_env_label)
        layout.addWidget(env_card)

        cam_card = Card()
        cam_head = QHBoxLayout()
        cam_head.setContentsMargins(0, 0, 0, 0)
        cam_head.addWidget(label("相机状态", "sectionTitle"))
        cam_head.addStretch(1)
        probe_btn = QPushButton("检测连接")
        probe_btn.setObjectName("secondaryButton")
        probe_btn.clicked.connect(self._status_probe_camera)
        cam_head.addWidget(probe_btn)
        cam_btn = QPushButton("刷新相机状态")
        cam_btn.setObjectName("secondaryButton")
        cam_btn.clicked.connect(self._status_camera)
        cam_head.addWidget(cam_btn)
        cam_card.body.addLayout(cam_head)
        self.status_camera_label = label("尚未查询。查询相机状态会临时连接相机，约需 1–2 分钟。", "sectionSub", wrap=True)
        cam_card.body.addWidget(self.status_camera_label)
        layout.addWidget(cam_card)

        lut_card = Card()
        lut_head = QHBoxLayout()
        lut_head.setContentsMargins(0, 0, 0, 0)
        lut_head.addWidget(label("滤镜状态", "sectionTitle"))
        lut_head.addStretch(1)
        lut_btn = QPushButton("刷新滤镜状态")
        lut_btn.setObjectName("secondaryButton")
        lut_btn.clicked.connect(self._status_lut)
        lut_head.addWidget(lut_btn)
        lut_card.body.addLayout(lut_head)
        self.status_lut_label = label("尚未查询。", "sectionSub", wrap=True)
        lut_card.body.addWidget(self.status_lut_label)
        layout.addWidget(lut_card)

        log_card = Card()
        log_card.body.addWidget(label("诊断日志", "sectionTitle"))
        self.status_log = LogBox(min_height=170)
        log_card.body.addWidget(self.status_log)
        layout.addWidget(log_card)
        layout.addStretch(1)
        return scroll

    def _status_check_env(self) -> None:
        def done(result: dict) -> None:
            items = result.get("items") or []
            lines = [f"{'✓' if i.get('ok') else '✗'} {i.get('name')}" +
                     (f" — {i.get('detail')}" if i.get("detail") else "") for i in items]
            ok = sum(1 for i in items if i.get("ok"))
            self.status_env_label.setText(f"环境检查：{ok}/{len(items)} 项通过。\n" + "\n".join(lines))
        self._start_sidecar("check_env", {}, log_box=self.status_log, on_done=done,
                            on_failed=lambda m: self.status_env_label.setText("环境检查失败：" + m))

    def _status_probe_camera(self) -> None:
        def done(result: dict) -> None:
            devices = result.get("devices") or []
            if not devices:
                self.status_camera_label.setText("未检测到 Sony 相机（当前没有 VID_054C 设备）。")
                return
            lines = []
            for d in devices:
                lines.append(f"{d.get('friendly_name') or 'Sony 相机'} · {d.get('mode')} · {d.get('driver_label')} · {d.get('status')}")
            self.status_camera_label.setText("检测到设备：\n" + "\n".join(lines))
        self._start_sidecar("camera_probe", {}, log_box=self.status_log, on_done=done, timeout_ms=60000)

    def _status_camera(self) -> None:
        def done(result: dict) -> None:
            parsed = result.get("parsed") or {}
            hooks = parsed.get("hooks") or {}
            active = [k for k, v in hooks.items() if v]
            plugin = {"running": "运行中", "not_deployed": "未安装插件"}.get(str(parsed.get("plugin")), "未知")
            lines = [
                f"型号：{parsed.get('model') or '—'}  系统版本：{parsed.get('build') or '—'}",
                f"主程序：{plugin}  已读回设置：{parsed.get('config_applied', '—')} 项",
                "已挂钩功能：" + ("、".join(active) if active else "（无）"),
                (parsed.get("_raw_tail") or ""),
            ]
            self.status_camera_label.setText("\n".join(x for x in lines if x))
        self._start_sidecar("status", {}, log_box=self.status_log, on_done=done,
                            on_failed=lambda m: self.status_camera_label.setText("查询相机状态失败：" + m),
                            timeout_ms=10 * 60 * 1000)

    def _status_lut(self) -> None:
        def done(result: dict) -> None:
            p = result.get("parsed") or {}
            text = (f"滤镜模块：{'已加载' if p.get('fl4_loaded') else '未加载'}；"
                    f"滤镜包数量：{p.get('packs', '—')}；当前套用：{p.get('selected', '未套用')}；"
                    f"ABI：{p.get('abi', '—')}；就绪：{'是' if p.get('ready') else '否'}")
            if p.get("indicators"):
                text += "\n" + "、".join(f"{k}={v}" for k, v in p["indicators"].items())
            self.status_lut_label.setText(text)
        self._start_sidecar("lut_stat", {}, log_box=self.status_log, on_done=done,
                            on_failed=lambda m: self.status_lut_label.setText("查询滤镜状态失败：" + m),
                            timeout_ms=10 * 60 * 1000)

    # ---------------------------------------------------------- 快门音效 page
    def _build_sfx_page(self) -> QWidget:
        scroll, layout = self._new_page()
        layout.addWidget(self._header(
            "快门音效", "把 MP3 / WAV 转为相机支持的 24 kHz 单声道 16-bit WAV。",
            Pill("音频工具", "info"),
        ))
        audio = Card()
        audio.body.addWidget(label("选择音频文件（支持 MP3 / WAV，MP3 需要 FFmpeg）", "sectionTitle"))
        row = QHBoxLayout()
        row.setContentsMargins(0, 0, 0, 0)
        row.setSpacing(8)
        self.sfx_path_edit = QLineEdit()
        self.sfx_path_edit.setReadOnly(True)
        self.sfx_path_edit.setPlaceholderText("尚未选择音频文件")
        row.addWidget(self.sfx_path_edit, 1)
        btn = QPushButton("选择 MP3 / WAV")
        btn.setObjectName("secondaryButton")
        btn.clicked.connect(self._sfx_pick_audio)
        row.addWidget(btn)
        audio.body.addLayout(row)
        self.sfx_info_label = label("尚未选择文件。WAV 由内置解码器处理；MP3 需系统 FFmpeg 或环境变量 A7R3_FFMPEG。", "sectionSub", wrap=True)
        audio.body.addWidget(self.sfx_info_label)
        layout.addWidget(audio)

        params_card = Card()
        params_card.body.addWidget(label("裁剪与音量", "sectionTitle"))
        grid = QGridLayout()
        grid.setContentsMargins(0, 0, 0, 0)
        grid.setHorizontalSpacing(12)
        grid.setVerticalSpacing(8)
        self.sfx_start_edit = QLineEdit("0")
        self.sfx_duration_edit = QLineEdit("0.65")
        self.sfx_gain_edit = QLineEdit("0")
        self.sfx_normalize_combo = QComboBox()
        self.sfx_normalize_combo.addItem("开（自动放大到合适音量）", True)
        self.sfx_normalize_combo.addItem("关（保持原音量，只做增益）", False)
        grid.addWidget(label("起始秒（跳过开头）", "sectionSub"), 0, 0)
        grid.addWidget(self.sfx_start_edit, 0, 1)
        grid.addWidget(label("保留时长（默认 0.65，最长 1.30）", "sectionSub"), 0, 2)
        grid.addWidget(self.sfx_duration_edit, 0, 3)
        grid.addWidget(label("音量增益（dB）", "sectionSub"), 1, 0)
        grid.addWidget(self.sfx_gain_edit, 1, 1)
        grid.addWidget(label("自动归一化", "sectionSub"), 1, 2)
        grid.addWidget(self.sfx_normalize_combo, 1, 3)
        grid.setColumnStretch(1, 1)
        grid.setColumnStretch(3, 1)
        params_card.body.addLayout(grid)
        out_row = QHBoxLayout()
        out_row.setContentsMargins(0, 0, 0, 0)
        out_row.setSpacing(8)
        self.sfx_outdir_edit = QLineEdit()
        self.sfx_outdir_edit.setReadOnly(True)
        self.sfx_outdir_edit.setPlaceholderText("默认输出目录（worker 的 build/shutter_sfx）")
        out_row.addWidget(self.sfx_outdir_edit, 1)
        out_btn = QPushButton("选择输出文件夹")
        out_btn.setObjectName("secondaryButton")
        out_btn.clicked.connect(self._sfx_pick_outdir)
        out_row.addWidget(out_btn)
        reset_btn = QPushButton("恢复默认")
        reset_btn.setObjectName("linkButton")
        reset_btn.clicked.connect(lambda: self.sfx_outdir_edit.clear())
        out_row.addWidget(reset_btn)
        params_card.body.addLayout(out_row)
        self.sfx_convert_btn = QPushButton("转换为相机支持的 WAV")
        self.sfx_convert_btn.setObjectName("primaryButton")
        self.sfx_convert_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self.sfx_convert_btn.clicked.connect(self._sfx_convert)
        params_card.body.addWidget(self.sfx_convert_btn)
        self.sfx_result_label = label("等待转换…", "sectionSub", wrap=True)
        params_card.body.addWidget(self.sfx_result_label)
        self.sfx_log = LogBox(min_height=160)
        params_card.body.addWidget(self.sfx_log)
        layout.addWidget(params_card)
        layout.addStretch(1)
        return scroll

    def _sfx_pick_audio(self) -> None:
        path, _ = QFileDialog.getOpenFileName(self, "选择音频文件", "", "音频文件 (*.wav *.mp3 *.flac *.m4a *.aac *.ogg);;所有文件 (*)")
        if not path:
            return
        self.sfx_path_edit.setText(path)
        self.sfx_info_label.setText("正在读取音频信息…")
        def done(result: dict) -> None:
            self.sfx_info_label.setText(
                f"格式：{result.get('format', '—')} · 采样率：{result.get('sample_rate', '—')} Hz · "
                f"声道：{result.get('channels', '—')} · 时长：{result.get('duration_sec', '—')} 秒 · "
                f"位深：{result.get('bits', '—')} · 大小：{fmt_size(int(result.get('size') or 0))}")
        self._start_sidecar("sfx_probe", {"path": path}, log_box=self.sfx_log, on_done=done,
                            on_failed=lambda m: self.sfx_info_label.setText("读取音频信息失败：" + m))

    def _sfx_pick_outdir(self) -> None:
        path = QFileDialog.getExistingDirectory(self, "选择输出文件夹")
        if path:
            self.sfx_outdir_edit.setText(path)

    def _sfx_convert(self) -> None:
        path = self.sfx_path_edit.text().strip()
        if not path:
            self.sfx_result_label.setText("请先选择音频文件。")
            return
        try:
            start_sec = float(self.sfx_start_edit.text().strip() or "0")
            duration_sec = float(self.sfx_duration_edit.text().strip() or "0.65")
            gain_db = float(self.sfx_gain_edit.text().strip() or "0")
        except ValueError:
            self.sfx_result_label.setText("起始秒、保留时长、增益必须是数字。")
            return
        params = {"input_path": path, "start_sec": start_sec, "duration_sec": duration_sec,
                  "gain_db": gain_db, "normalize": bool(self.sfx_normalize_combo.currentData())}
        outdir = self.sfx_outdir_edit.text().strip()
        if outdir:
            params["output_dir"] = outdir
        self.sfx_convert_btn.setEnabled(False)
        self.sfx_result_label.setText("正在转换…")
        def done(result: dict) -> None:
            self.sfx_convert_btn.setEnabled(True)
            self.sfx_result_label.setText(
                f"完成：{result.get('output_path')}（{result.get('sample_rate')} Hz · {result.get('channels')} 声道 · "
                f"{result.get('bits')}-bit · {result.get('output_duration_sec')} 秒 · {fmt_size(int(result.get('output_size') or 0))}）"
                + (" · 已按设置时长裁剪" if result.get("truncated") else ""))
        def bad(message: str) -> None:
            self.sfx_convert_btn.setEnabled(True)
            self.sfx_result_label.setText("转换失败：" + message)
        self._start_sidecar("sfx_convert", params, log_box=self.sfx_log, on_done=done, on_failed=bad,
                            timeout_ms=10 * 60 * 1000)

    # ---------------------------------------------------------- 照片接收 page
    def _build_receive_page(self) -> QWidget:
        scroll, layout = self._new_page()
        layout.addWidget(self._header(
            "照片接收", "USB3 PC Remote 直连接收 cRAW，或启动内置 FTP 服务器接收相机上传。",
            Pill("接收工具", "info"),
        ))
        ptp = Card()
        ptp_head = QHBoxLayout()
        ptp_head.setContentsMargins(0, 0, 0, 0)
        ptp_head.addWidget(label("照片接收（USB3 PC Remote 直连）", "sectionTitle"))
        ptp_head.addStretch(1)
        for text, slot in (("检测相机", self._ptp_info), ("开始接收", self._ptp_start),
                           ("停止接收", self._ptp_stop)):
            b = QPushButton(text)
            b.setObjectName("secondaryButton")
            b.clicked.connect(slot)
            ptp_head.addWidget(b)
        ptp.body.addLayout(ptp_head)
        ptp.body.addWidget(label(
            "前置条件：相机开启 PC Remote（PC 遥控），用 USB3 数据线直连电脑并保持开机。程序通过 PTP 实时接收连拍缓存中的 cRAW，"
            "可同时导出 ARW/DNG 与预览图；原图仍保留在相机卡上。接收期间请勿拔线，结束时点「停止接收」。",
            "sectionSub", wrap=True))
        ptp_dir_row = QHBoxLayout()
        ptp_dir_row.setContentsMargins(0, 0, 0, 0)
        self.ptp_dir_edit = QLineEdit()
        self.ptp_dir_edit.setReadOnly(True)
        self.ptp_dir_edit.setPlaceholderText("默认输出目录（worker 的 build/ptp_out）")
        ptp_dir_row.addWidget(self.ptp_dir_edit, 1)
        pb = QPushButton("选择文件夹")
        pb.setObjectName("secondaryButton")
        pb.clicked.connect(lambda: self._pick_dir_into(self.ptp_dir_edit))
        ptp_dir_row.addWidget(pb)
        rb = QPushButton("恢复默认")
        rb.setObjectName("linkButton")
        rb.clicked.connect(lambda: self.ptp_dir_edit.clear())
        ptp_dir_row.addWidget(rb)
        ptp.body.addLayout(ptp_dir_row)
        opts = QHBoxLayout()
        opts.setContentsMargins(0, 0, 0, 0)
        self.ptp_arw_cb = QCheckBox("同时导出 ARW")
        self.ptp_arw_cb.setChecked(True)
        self.ptp_dng_cb = QCheckBox("同时导出 DNG")
        self.ptp_preview_cb = QCheckBox("同时导出预览图")
        opts.addWidget(self.ptp_arw_cb)
        opts.addWidget(self.ptp_dng_cb)
        opts.addWidget(self.ptp_preview_cb)
        opts.addStretch(1)
        ptp.body.addLayout(opts)
        self.ptp_status_label = label("未运行。", "sectionSub", wrap=True)
        ptp.body.addWidget(self.ptp_status_label)
        prow = QHBoxLayout()
        prow.setContentsMargins(0, 0, 0, 0)
        ob = QPushButton("打开接收目录")
        ob.setObjectName("secondaryButton")
        ob.clicked.connect(lambda: self._open_worker_folder(self.ptp_dir_edit.text().strip() or "build/ptp_out"))
        prow.addWidget(ob)
        prow.addStretch(1)
        ptp.body.addLayout(prow)
        self.ptp_info_label = label("", "sectionSub", wrap=True)
        ptp.body.addWidget(self.ptp_info_label)
        layout.addWidget(ptp)

        ftp = Card()
        ftp_head = QHBoxLayout()
        ftp_head.setContentsMargins(0, 0, 0, 0)
        ftp_head.addWidget(label("FTP 接收服务器（内置）", "sectionTitle"))
        ftp_head.addStretch(1)
        for text, slot in (("启动服务器", self._ftp_start), ("停止服务器", self._ftp_stop)):
            b = QPushButton(text)
            b.setObjectName("secondaryButton")
            b.clicked.connect(slot)
            ftp_head.addWidget(b)
        ftp.body.addLayout(ftp_head)
        ftp.body.addWidget(label(
            "相机端在扩展菜单开启「后台FTP上传」后，会把新拍的 ARW 经 Wi-Fi 自动传到此处（原图保留在相机卡上）。"
            "使用顺序：启动服务器 → 生成 FTP.CFG 到 sd_card 文件夹 → 将 sd_card 内文件复制到 SD 卡根目录 → 相机连接同一局域网后启用上传。",
            "sectionSub", wrap=True))
        fg = QGridLayout()
        fg.setContentsMargins(0, 0, 0, 0)
        fg.setHorizontalSpacing(10)
        fg.setVerticalSpacing(7)
        self.ftp_port_edit = QLineEdit("2121")
        self.ftp_user_edit = QLineEdit("camera")
        self.ftp_pass_edit = QLineEdit("secret")
        self.ftp_pass_edit.setEchoMode(QLineEdit.EchoMode.Password)
        self.ftp_ssid_edit = QLineEdit()
        self.ftp_ssid_edit.setPlaceholderText("留空 = 相机手动联网")
        self.ftp_psk_edit = QLineEdit()
        self.ftp_psk_edit.setEchoMode(QLineEdit.EchoMode.Password)
        self.ftp_psk_edit.setPlaceholderText("留空 = 相机手动联网")
        fg.addWidget(label("监听端口", "sectionSub"), 0, 0)
        fg.addWidget(self.ftp_port_edit, 0, 1)
        fg.addWidget(label("用户名", "sectionSub"), 0, 2)
        fg.addWidget(self.ftp_user_edit, 0, 3)
        fg.addWidget(label("密码", "sectionSub"), 1, 0)
        fg.addWidget(self.ftp_pass_edit, 1, 1)
        fg.addWidget(label("Wi-Fi SSID（可选）", "sectionSub"), 1, 2)
        fg.addWidget(self.ftp_ssid_edit, 1, 3)
        fg.addWidget(label("Wi-Fi 密码 PSK（可选）", "sectionSub"), 2, 0)
        fg.addWidget(self.ftp_psk_edit, 2, 1)
        for c in (1, 3):
            fg.setColumnStretch(c, 1)
        ftp.body.addLayout(fg)
        fdir = QHBoxLayout()
        fdir.setContentsMargins(0, 0, 0, 0)
        self.ftp_dir_edit = QLineEdit()
        self.ftp_dir_edit.setReadOnly(True)
        self.ftp_dir_edit.setPlaceholderText("默认接收目录（worker 的 build/ftp_uploads）")
        fdir.addWidget(self.ftp_dir_edit, 1)
        fb = QPushButton("选择文件夹")
        fb.setObjectName("secondaryButton")
        fb.clicked.connect(lambda: self._pick_dir_into(self.ftp_dir_edit))
        fdir.addWidget(fb)
        frb = QPushButton("恢复默认")
        frb.setObjectName("linkButton")
        frb.clicked.connect(lambda: self.ftp_dir_edit.clear())
        fdir.addWidget(frb)
        ftp.body.addLayout(fdir)
        self.ftp_status_label = label("未启动。", "sectionSub", wrap=True)
        ftp.body.addWidget(self.ftp_status_label)
        frow = QHBoxLayout()
        frow.setContentsMargins(0, 0, 0, 0)
        for text, slot in (
            ("生成 FTP.CFG 到 sd_card 文件夹", self._ftp_gen_config),
            ("打开保存目录", lambda: self._open_worker_folder(self.ftp_dir_edit.text().strip() or "build/ftp_uploads")),
            ("打开 SD 卡文件夹", self._open_worker_sd_card),
        ):
            b = QPushButton(text)
            b.setObjectName("secondaryButton")
            b.clicked.connect(slot)
            frow.addWidget(b)
        frow.addStretch(1)
        ftp.body.addLayout(frow)
        self.ftp_info_label = label("", "sectionSub", wrap=True)
        ftp.body.addWidget(self.ftp_info_label)
        layout.addWidget(ftp)

        log_card = Card()
        log_card.body.addWidget(label("接收日志", "sectionTitle"))
        self.receive_log = LogBox(min_height=170)
        log_card.body.addWidget(self.receive_log)
        layout.addWidget(log_card)
        layout.addStretch(1)
        return scroll

    def _pick_dir_into(self, edit: QLineEdit) -> None:
        path = QFileDialog.getExistingDirectory(self, "选择文件夹")
        if path:
            edit.setText(path)

    def _receive_session(self) -> SidecarSession:
        if self.sidecar_session is None:
            self.sidecar_session = SidecarSession(self)
            self.sidecar_session.log.connect(lambda text: self._sidecar_log(self.receive_log, text))
            self.sidecar_session.response.connect(self._on_receive_response)
        return self.sidecar_session

    def _receive_call(self, method: str, params: dict[str, Any], kind: str) -> None:
        if self.receive_busy:
            self._sidecar_log(self.receive_log, "[提示] 上一个接收操作仍在进行，请稍候。")
            return
        self.receive_busy = True
        self._receive_pending = (self._receive_session().call(method, params), kind)

    def _on_receive_response(self, rid: int, result: object, error: str) -> None:
        pending = self._receive_pending
        if pending is None or rid != pending[0]:
            return
        self.receive_busy = False
        self._receive_pending = None
        kind = pending[1]
        data = result if isinstance(result, dict) else {}
        if error:
            self._sidecar_log(self.receive_log, f"[失败] {error}")
            if kind.startswith("ptp"):
                self.ptp_status_label.setText("操作失败：" + error)
            elif kind.startswith("ftp"):
                self.ftp_status_label.setText("操作失败：" + error)
            else:
                self.ftp_info_label.setText("操作失败：" + error)
            return
        if kind.startswith("ptp"):
            self._update_ptp_status(data, kind)
        elif kind.startswith("ftp"):
            self._update_ftp_status(data, kind)
        elif kind == "open":
            self.ptp_info_label.setText("已打开接收目录。")
        elif kind == "open_ftp":
            self.ftp_info_label.setText("已打开保存目录。")
        elif kind == "open_sd":
            self.ftp_info_label.setText("已打开 SD 卡文件夹。")
            if data.get("path"):
                self.ftp_info_label.setText("已打开 SD 卡文件夹：" + str(data.get("path")))

    def _update_ptp_status(self, data: dict, kind: str) -> None:
        if kind == "ptp_info":
            self.ptp_info_label.setText(str(data.get("output_tail") or "检测完成。"))
            return
        running = bool(data.get("running", self.ptp_running))
        if kind == "ptp_start":
            if not running:
                self.ptp_status_label.setText("启动失败：接收进程未运行，请查看日志。")
                return
        self.ptp_running = running
        stats = data.get("stats") or {}
        status_text = "运行中" if running else "未运行"
        self.ptp_status_label.setText(
            f"接收状态：{status_text} · 已接收 {stats.get('count', 0)} 张 · "
            f"{fmt_size(int(stats.get('bytes') or 0))}"
            + (f" · 最近速度 {stats.get('last_speed')} MB/s" if stats.get("last_speed") is not None else "")
            + (f" · 平均 {stats.get('avg_speed')} MB/s" if stats.get("avg_speed") is not None else ""))
        if kind == "ptp_stop":
            self.ptp_info_label.setText("已停止接收。")

    def _update_ftp_status(self, data: dict, kind: str) -> None:
        if kind == "ftp_gen_config":
            self.ftp_info_label.setText(
                f"已生成相机 FTP 配置：{data.get('written')}（host={data.get('host')}, port={data.get('port')}）。"
                "请将 sd_card 文件夹内文件复制到 SD 卡根目录。")
            return
        if kind == "ftp_start":
            running = bool(data.get("running", self.ftp_running))
            if not running:
                self.ftp_status_label.setText("启动失败：FTP 服务器未运行，请查看日志（可能端口被占用）。")
                return
        self.ftp_running = bool(data.get("running", self.ftp_running))
        stats = data.get("stats") or {}
        ip = data.get("lan_ip") or data.get("host") or "本机IP"
        port = data.get("port") or self.ftp_port_edit.text().strip() or "2121"
        status_text = f"运行中 {ip}:{port}" if self.ftp_running else "未启动"
        self.ftp_status_label.setText(
            f"服务器状态：{status_text} · 已接收 {stats.get('count', 0)} 个文件 · "
            f"{fmt_size(int(stats.get('bytes') or 0))}"
            + (f" · 平均 {stats.get('avg_speed')} MB/s" if stats.get("avg_speed") is not None else ""))
        if kind == "ftp_stop":
            self.ftp_info_label.setText("FTP 服务器已停止。")

    def _ptp_info(self) -> None:
        self._receive_call("ptp", {"action": "info"}, "ptp_info")

    def _ptp_start(self) -> None:
        params = {"action": "start", "watch_arw": self.ptp_arw_cb.isChecked(),
                  "watch_dng": self.ptp_dng_cb.isChecked(), "watch_preview": self.ptp_preview_cb.isChecked()}
        directory = self.ptp_dir_edit.text().strip()
        if directory:
            params["out_dir"] = directory
        self._receive_call("ptp", params, "ptp_start")

    def _ptp_stop(self) -> None:
        self._receive_call("ptp", {"action": "stop"}, "ptp_stop")

    def _ftp_start(self) -> None:
        try:
            port = int(self.ftp_port_edit.text().strip() or "2121")
        except ValueError:
            self.ftp_status_label.setText("端口必须是数字。")
            return
        params = {"action": "start", "port": port, "user": self.ftp_user_edit.text().strip(),
                  "pass": self.ftp_pass_edit.text()}
        directory = self.ftp_dir_edit.text().strip()
        if directory:
            params["dir"] = directory
        self._receive_call("ftp", params, "ftp_start")

    def _ftp_stop(self) -> None:
        self._receive_call("ftp", {"action": "stop"}, "ftp_stop")

    def _ftp_gen_config(self) -> None:
        try:
            port = int(self.ftp_port_edit.text().strip() or "2121")
        except ValueError:
            self.ftp_info_label.setText("端口必须是数字。")
            return
        params = {"action": "gen_config", "port": port, "user": self.ftp_user_edit.text().strip(),
                  "pass": self.ftp_pass_edit.text(), "ssid": self.ftp_ssid_edit.text(),
                  "psk": self.ftp_psk_edit.text()}
        self._receive_call("ftp", params, "ftp_gen_config")

    def _open_worker_folder(self, path: str) -> None:
        self._receive_call("open_folder", {"path": path}, "open")

    def _open_worker_sd_card(self) -> None:
        self._receive_call("sd_card", {"action": "open"}, "open_sd")

    # ----------------------------------------------------------- navigation
    def goto(self, view: str) -> None:
        if view not in self.pages:
            return
        self.current_view = view
        self.stack.setCurrentWidget(self.pages[view])
        group = VIEW_GROUP.get(view)
        if group and not self.nav_expanded.get(group):
            self.nav_expanded[group] = True
            self._update_nav_group_visibility()
        for key, btn in self.nav_buttons.items():
            btn.setProperty("active", "true" if key == view else "false")
            btn.style().unpolish(btn)
            btn.style().polish(btn)
            btn.update()
        if view == "camera":
            self.update_admin_ui()
        elif view == "backups":
            self.refresh_backups()
        elif view == "resources":
            try:
                self.refresh_payload_info()
            except Exception:
                pass
        elif view == "lut":
            self.refresh_lut_targets()
            if not self.test_mode and not self.lut_repo_packs and not self.lut_repo_busy and not self.lut_busy:
                QTimer.singleShot(120, self._check_lut_repo)
        elif view == "features":
            if not self.test_mode and not self.features_loaded_once:
                QTimer.singleShot(150, lambda: self.refresh_features(force=False))

    # --------------------------------------------------------------- drives
    def _on_show_all_toggled(self, checked: bool) -> None:
        self.show_all_drives = bool(checked)
        self._save_settings()
        self.refresh_drives(auto_select=False)

    def refresh_drives(self, auto_select: bool = False) -> None:
        try:
            all_drives = self.manager.list_drives()
        except Exception as exc:
            all_drives = []
            self.drive_hint.setText(f"读取磁盘列表失败：{exc}")
        test_drives = [d for d in all_drives if d.get("test_mode")]
        removable = [d for d in all_drives if not d.get("test_mode") and d.get("is_removable")]
        fixed = [d for d in all_drives if not d.get("test_mode") and not d.get("is_removable")]

        self.show_all_cb.blockSignals(True)
        self.show_all_cb.setChecked(bool(self.show_all_drives))
        self.show_all_cb.blockSignals(False)
        self.show_all_cb.setVisible(bool(fixed))

        displayed = test_drives + removable + (fixed if self.show_all_drives else [])
        roots = [d["root"] for d in displayed]
        if self.selected_root not in roots:
            self.selected_root = None
        if self.selected_root is None and (auto_select or self.selected_root is None):
            preferred = test_drives[0] if test_drives else (removable[0] if removable else None)
            if preferred is not None:
                self.selected_root = preferred["root"]

        while self.drive_list_layout.count():
            item = self.drive_list_layout.takeAt(0)
            widget = item.widget()
            if widget is not None:
                widget.hide()
                widget.setParent(None)
                widget.deleteLater()
        self.drive_rows = []

        if not displayed:
            empty = QFrame()
            empty.setObjectName("neutralPanel")
            el = QVBoxLayout(empty)
            el.setContentsMargins(16, 16, 16, 16)
            el.setSpacing(5)
            el.addWidget(label("未发现可移动存储卡", "panelTitle"))
            hint = "请插入读卡器后点击「刷新磁盘」。"
            if fixed:
                hint += "部分读卡器把存储卡识别为本地磁盘；勾选下方选项后可手动选择并再次确认。"
            el.addWidget(label(hint, "panelText", wrap=True))
            self.drive_list_layout.addWidget(empty)
        else:
            for d in displayed:
                row = DriveRow(d)
                row.setAutoExclusive(True)
                row.setChecked(d["root"] == self.selected_root)
                row.clicked.connect(lambda _checked=False, drive=d: self._on_drive_clicked(drive))
                self.drive_list_layout.addWidget(row)
                self.drive_rows.append(row)
        if self.test_mode:
            self.drive_hint.setText("自动化测试目标已启用：仅用于验证流程，不会写入真实存储卡。")
        else:
            self.drive_hint.setText("写入前会自动校验随包文件；点击某个盘符后才会显示本次写入预览。")
        self._update_sd_plan(self.selected_root, selection_changed=True)
        self._refresh_backup_drives()
        self._save_settings()

    def _on_drive_clicked(self, drive: dict[str, Any]) -> None:
        self.selected_root = drive["root"]
        self._save_settings()
        self._update_sd_plan(self.selected_root, selection_changed=True)

    def _find_drive(self, root: str | None) -> dict[str, Any] | None:
        if not root:
            return None
        try:
            for d in self.manager.list_drives():
                if d["root"] == root:
                    return d
        except Exception:
            pass
        return None

    def _update_sd_plan(self, root: str | None, *, selection_changed: bool = False) -> None:
        if selection_changed and root != self.planned_root:
            self.planned_root = root
            self.sd_ready = False
            self.sd_result_banner.hide()
            self.sd_next_btn.hide()
            self.sd_install_btn.setText("选择存储卡后继续")
        self.sd_plan = None
        self.preview_error.hide()
        if root is None:
            self.preview_target.setText("尚未选择存储卡")
            self.preview_summary.setText("选择左侧存储卡后，这里会显示本次写入清单。")
            self.preview_details.setText("")
            self.sd_install_btn.setEnabled(False)
            self.sd_install_btn.setText("选择存储卡后继续")
            self.sd_next_btn.hide()
            self._update_step_states()
            return
        try:
            plan = self.manager.plan_install(root)
        except SDCardError as exc:
            self.sd_plan = None
            self.preview_target.setText(root)
            self.preview_summary.setText("当前无法写入这个目标，请先处理下面的问题。")
            self.preview_details.setText("")
            self.preview_error.setText(str(exc))
            self.preview_error.show()
            self.sd_install_btn.setEnabled(False)
            self.sd_install_btn.setText("请先解决目标问题")
            self.sd_next_btn.hide()
            self._update_step_states()
            return
        self.sd_plan = plan
        added = sum(1 for o in plan["operations"] if o["action"] == "add")
        updated = sum(1 for o in plan["operations"] if o["action"] == "update")
        unchanged = len(plan["unchanged"])
        self.preview_target.setText(plan["target_display"])
        self.preview_summary.setText(
            f"新增 {added}  ·  更新 {updated}  ·  保持 {unchanged}" if plan["operations"]
            else "文件完全一致，无需改写；点击下方按钮可重新校验。"
        )
        free = (plan["target"].get("free_bytes") or 0) / (1024 ** 3)
        details = f"{plan['target'].get('filesystem') or '未知文件系统'}   可用 {free:.1f} GB\n逐文件 SHA-256 校验 · 写入前自动备份"
        if plan["target"].get("drive_type") == "fixed" and not plan.get("test_mode"):
            details += "\n这是本地磁盘：写入前还会要求你勾选确认。"
        self.preview_details.setText(details)
        self.sd_install_btn.setEnabled(self.sd_thread is None or not self.sd_thread.isRunning())
        self.sd_install_btn.setText("一键写入 SD 卡" if plan["operations"] else "校验此卡（已是最新）")
        self.sd_next_btn.setVisible(self.sd_ready)
        self._update_step_states()

    def _update_step_states(self) -> None:
        if not hasattr(self, "step_sd"):
            return
        self.step_sd.set_state("done" if self.sd_ready else ("active" if self.selected_root else "todo"))
        if self.camera_entry_ready:
            self.step_camera.set_state("done")
            self.step_trigger.set_state("active" if self.sd_ready else "todo")
        else:
            self.step_camera.set_state("active" if self.sd_ready else "todo")
            self.step_trigger.set_state("todo")
        if self.sd_ready:
            self.home_status_pill.setText("SD 卡已就绪")
            self.home_status_pill.set_kind("success")
        elif self.selected_root:
            self.home_status_pill.setText("SD 卡功能无需管理员")
            self.home_status_pill.set_kind("info")
        else:
            self.home_status_pill.setText("等待插入存储卡")
            self.home_status_pill.set_kind("neutral")

    # ------------------------------------------------------------- SD install
    def confirm_and_install_sd(self) -> None:
        if self._blocked_by_update("写入 SD 卡"):
            return
        if self.sd_thread is not None and self.sd_thread.isRunning():
            return
        if not self.selected_root:
            QMessageBox.information(self, "还没选择存储卡", "请先插入存储卡并在列表中选择盘符。")
            return
        self._update_sd_plan(self.selected_root)
        if self.sd_plan is None:
            QMessageBox.warning(self, "当前目标无法写入", self.preview_error.text() or "请检查存储卡后重试。")
            return
        dlg = SDConfirmDialog(self.sd_plan, self)
        if dlg.exec() != QDialog.DialogCode.Accepted:
            return
        self._start_sd_install(self.selected_root)

    def _start_sd_install(self, target: str) -> None:
        if self.sd_thread is not None and self.sd_thread.isRunning():
            return
        self.sd_ready = False
        self.sd_result_banner.hide()
        self.sd_next_btn.hide()
        self.sd_progress.start(0, "正在校验随包资源并准备写入…")
        self.sd_install_btn.setEnabled(False)
        self.sd_install_btn.setText("正在写入…")
        self.drive_list_widget.setEnabled(False)
        self.show_all_cb.setEnabled(False)
        self._append_activity_plain(f"=== 开始 SD 卡写入：{target} ===")
        self.activity_log.append_line(f"目标：{target}")
        thread = SDInstallThread(self.manager, target)
        self.sd_thread = thread
        thread.log.connect(self._on_sd_log)
        thread.progress.connect(self._on_sd_progress)
        thread.succeeded.connect(self._on_sd_install_done)
        thread.failed.connect(self._on_sd_install_failed)
        thread.finished.connect(self._on_sd_thread_finished)
        thread.start()

    def _on_sd_log(self, line: str) -> None:
        self._append_activity_plain(line)

    def _on_sd_progress(self, done: int, total: int, text: str) -> None:
        self.sd_progress.update_progress(done, total, text)

    def _on_sd_thread_finished(self) -> None:
        if self.sd_thread is not None:
            self.sd_thread.deleteLater()
        self.sd_thread = None
        self.drive_list_widget.setEnabled(True)
        self.show_all_cb.setEnabled(True)
        if self.sd_plan is not None:
            self.sd_install_btn.setEnabled(True)

    def _on_sd_install_done(self, result: dict[str, Any]) -> None:
        self.sd_progress.finish()
        self.sd_ready = True
        self.sd_result_banner.setObjectName("successPanel")
        self.sd_result_banner.style().unpolish(self.sd_result_banner)
        self.sd_result_banner.style().polish(self.sd_result_banner)
        self._update_step_states()
        if result.get("status") == "already_current":
            title = "此卡已经是最新版本"
            text = f"完整性校验通过，未写入文件。共 {result.get('total_files', 0)} 个受管理文件全部一致。"
            self._append_activity_plain("结果：already_current，已通过完整性校验，无需写入。")
        else:
            title = "SD 卡已就绪"
            text = (f"新增 {result.get('added', 0)} 个、更新 {result.get('updated', 0)} 个文件，逐文件 SHA-256 校验通过。"
                    f"备份编号 {result.get('backup_id', '?')}；需要时可在「备份与回滚」撤销。")
            self._append_activity_plain(
                f"结果：installed，新增 {result.get('added', 0)}，更新 {result.get('updated', 0)}，"
                f"备份编号 {result.get('backup_id')}。"
            )
        self.sd_result_banner.set_text(title, text)
        self.sd_result_banner.show()
        self.sd_next_btn.show()
        self.sd_install_btn.setText("再次校验 / 更新此卡")
        self.preview_summary.setText("写入完成，可以继续安装相机入口。")
        self.refresh_backups()
        # Re-plan in-place without discarding the success state.
        self._update_sd_plan(self.selected_root)

    def _on_sd_install_failed(self, message: str, backup_id: str, rolled_back: bool) -> None:
        self.sd_progress.hide()
        self.sd_ready = False
        self._update_step_states()
        self.sd_result_banner.set_text("写入未完成", message)
        self.sd_result_banner.setObjectName("dangerPanel")
        self.sd_result_banner.style().unpolish(self.sd_result_banner)
        self.sd_result_banner.style().polish(self.sd_result_banner)
        self.sd_result_banner.show()
        self.sd_next_btn.hide()
        self.preview_summary.setText("本次写入失败；请查看错误信息和操作日志。")
        self.preview_error.setText(message)
        self.preview_error.show()
        self._append_activity_plain(f"结果：失败，自动回退={'是' if rolled_back else '否/需检查'}，{message}")
        self.refresh_backups()
        if backup_id and rolled_back:
            self._append_activity_plain(f"本次修改已按备份 {backup_id} 自动回退；原照片和用户文件未动。")
        self._report_error(
            "sd_install_failed", message, component="sd_manager", stage="sd_install",
            exc_type="InstallFailed", user_facing_title="SD 卡写入失败",
            extra_log=self._tail_ui_text(self.activity_log.toPlainText() if hasattr(self, "activity_log") else ""),
            context={"rolled_back": bool(rolled_back), "backup_id": backup_id,
                     "drive": str(self.selected_root or "")},
        )
        QMessageBox.warning(self, "SD 卡写入失败", message)

    def recheck_payload(self) -> None:
        try:
            self.payload = load_payload(runtime.payload_root())
            self.manager = SDCardManager(
                runtime.payload_root(), runtime.backup_root(),
                allow_test_targets=self.test_mode, test_target=self.test_target,
            )
            self._populate_files_table()
            self.files_card_sub.setText(
                f"{len(self.payload['files'])} 个文件 · 共 {fmt_size(self.payload['total_size'])} · 所有文件的 SHA-256 均已验证"
            )
            self.resource_pill.setText("SHA-256 校验通过")
            self.resource_pill.set_kind("success")
            self._append_activity_plain("重新校验随包资源：全部通过。")
            QMessageBox.information(self, "校验通过", "随包文件和清单哈希全部一致，可以安全写入。")
        except Exception as exc:
            self.resource_pill.setText("校验失败")
            self.resource_pill.set_kind("danger")
            self._append_activity_plain(f"随包校验失败：{exc}")
            self._report_error(
                "payload_integrity_failed", str(exc), component="updater", stage="payload_recheck",
                exc_type=type(exc).__name__, user_facing_title="随包资源校验失败",
                extra_log=self._tail_ui_text(self.activity_log.toPlainText() if hasattr(self, "activity_log") else ""),
            )
            QMessageBox.critical(self, "随包资源损坏", f"校验失败，已禁止使用该资源包写入：\n\n{exc}")

    def refresh_payload_info(self) -> None:
        # Lightweight re-check of the manifest (does not reset the manager).
        self.payload = load_payload(runtime.payload_root())
        try:
            self.files_card_sub.setText(
                f"{len(self.payload['files'])} 个文件 · 共 {fmt_size(self.payload['total_size'])} · 所有文件的 SHA-256 均已验证"
            )
            self.resource_pill.setText("SHA-256 校验通过")
            self.resource_pill.set_kind("success")
        except Exception:
            pass

    # ------------------------------------------------------------ elevation
    def update_admin_ui(self) -> None:
        if not hasattr(self, "admin_banner"):
            return
        self.admin_state = is_admin()
        if self.admin_state:
            self.admin_banner.hide()
            self.admin_pill.setText("管理员权限已就绪")
            self.admin_pill.set_kind("success")
        else:
            self.admin_banner.show()
            self.admin_pill.setText("SD 卡可用 · 相机需管理员")
            self.admin_pill.set_kind("warning")
        self._refresh_camera_buttons()

    def on_elevate(self) -> None:
        if self.admin_state:
            return
        self._save_settings()
        if relaunch_elevated(self.current_view):
            self._closing = True
            QTimer.singleShot(150, QApplication.instance().quit)
        else:
            QMessageBox.warning(
                self, "无法以管理员身份重启",
                "UAC 提权被取消或无法启动新实例。你可以保存好当前工作，关闭应用后右键 exe 选择“以管理员身份运行”。",
            )

    # ------------------------------------------------------------ camera UI
    def _set_camera_busy(self, busy: bool) -> None:
        self.camera_busy = busy
        self._refresh_camera_buttons()
        if busy:
            self.camera_progress.start(0, "相机操作进行中…请勿拔线、断电或关闭应用。")
        else:
            self.camera_progress.hide()

    def _refresh_camera_buttons(self) -> None:
        if not hasattr(self, "btn_camera_check"):
            return
        enabled = self.admin_state and not self.camera_busy
        for btn in (self.btn_camera_check, self.btn_camera_install, self.btn_camera_restore):
            btn.setEnabled(enabled)

    def _require_admin(self) -> bool:
        if self.admin_state:
            return True
        answer = QMessageBox.question(
            self, "需要管理员权限",
            "相机操作需要管理员权限。现在以管理员身份重启应用吗？\n"
            "仅准备 SD 卡不需要管理员。",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            QMessageBox.StandardButton.Yes,
        )
        if answer == QMessageBox.StandardButton.Yes:
            self.on_elevate()
        return False

    def _clear_camera_log(self) -> None:
        if self.camera_busy:
            return
        self.camera_log.clear_log()
        self.camera_log_lines.clear()

    def _start_camera_action(self, action: str, *, approved_flash: bool = False,
                             skip_backup: bool = False, reboot: bool = False) -> None:
        if self.camera_busy:
            return
        self._set_camera_busy(True)
        self.camera_action = action
        self.camera_log_lines = []
        if self.camera_log.toPlainText().strip():
            self.camera_log.append_line("")
        self.camera_log.append_line(f"────  开始相机操作：{action}  ────")
        self.camera_summary_panel.hide()
        worker = CameraWorker(self)
        self.camera_worker = worker
        worker.log.connect(self._on_camera_log)
        worker.finished.connect(self._on_camera_finished)
        worker.failed.connect(self._on_camera_failed)
        worker.run(action, approved_flash=approved_flash, skip_backup=skip_backup,
                   reboot=reboot, restore_after=True)

    def _on_camera_log(self, line: str) -> None:
        self.camera_log_lines.append(line)
        self.camera_log.append_line(line)
        log.info("[camera] %s", line)
        try:
            error_report.update_camera_info(line)
        except Exception:
            pass

    def _on_camera_finished(self, result: dict[str, Any]) -> None:
        action = self.camera_action
        self._set_camera_busy(False)
        summary = extract_camera_summary(self.camera_log_lines)
        if summary:
            self.camera_summary.setText("\n".join(summary))
            self.camera_summary_panel.show()
            joined = "\n".join(summary)
            if ("已就绪" in joined or "存在" in joined) and "已启用" in joined:
                if "全零" in joined and "/etc/a7r3_off" in joined and "不存在" in joined:
                    self.camera_entry_ready = True
        if action == "install":
            self.camera_entry_ready = True
            self._update_step_states()
            QMessageBox.information(
                self, "固化入口已写入",
                "相机入口安装流程已完成。\n\n请彻底冷重启相机（拔插电池或关机重新开机）。"
                "重启后按 MENU → 设置 → 第 7 页，应看到「一键注入」。\n\n"
                "之后每次冷启动只需点击「一键注入」加载 SD 卡上的插件；日常升级插件只需更新 SD 卡。",
            )
        elif action == "restore":
            self.camera_entry_ready = False
            self._update_step_states()
            QMessageBox.information(
                self, "相机入口已回滚",
                "已发送回滚指令：删除 /etc/ld.so.preload 与 /etc/A7R3PRE.SO。\n\n"
                "请彻底冷重启相机。照片、SD 卡文件和用户配置不受影响；nflasha5 头部保持全零。",
            )
        # Return code is zero and worker already reports non-zero as failed.
        self.camera_worker = None

    def _on_camera_failed(self, message: str) -> None:
        self._set_camera_busy(False)
        self.camera_worker = None
        self.camera_summary.setText(f"操作未完成：{message}")
        self.camera_summary_panel.show()
        self.camera_log.append_line(f"[失败] {message}")
        log.warning("[camera] failed: %s", message)
        self._report_error(
            "camera_operation_failed", message, component="camera_worker",
            stage=f"camera_{self.camera_action or 'operation'}", exc_type="OperationFailed",
            user_facing_title="相机操作未完成",
            extra_log="\n".join(self.camera_log_lines[-200:]),
            context={"action": self.camera_action},
        )
        # Try to surface the most recent concrete error line from the log.
        tail = ""
        for line in reversed(self.camera_log_lines[-12:]):
            if any(k in line for k in ("[!]", "ERROR", "失败", "Traceback", "Error")):
                tail = line.strip()
                break
        extra = f"\n\n最近一条错误：{tail}" if tail else ""
        QMessageBox.warning(
            self, "相机操作未完成",
            f"{message}{extra}\n\n提示：如果刚开始了闪存写入，先不要拔线或断电。"
            "重新连接后先点「只读检查状态」，确认是否已经处于可重试的稳定状态。",
        )

    def camera_check(self) -> None:
        if self._blocked_by_update("连接相机"):
            return
        if not self._require_admin() or self.camera_busy:
            return
        self._start_camera_action("check")

    def camera_install(self) -> None:
        if self._blocked_by_update("连接相机"):
            return
        if not self._require_admin() or self.camera_busy:
            return
        dlg = CameraConfirmDialog("install", self)
        if dlg.exec() != QDialog.DialogCode.Accepted or not dlg.approved_flash:
            return
        self._start_camera_action(
            "install", approved_flash=True, skip_backup=dlg.skip_backup, reboot=dlg.reboot,
        )

    def camera_restore(self) -> None:
        if self._blocked_by_update("连接相机"):
            return
        if not self._require_admin() or self.camera_busy:
            return
        dlg = CameraConfirmDialog("restore", self)
        if dlg.exec() != QDialog.DialogCode.Accepted or not dlg.approved_flash:
            return
        self._start_camera_action("restore", approved_flash=True)

    # --------------------------------------------------------------- backups
    def _refresh_backup_drives(self) -> None:
        if not hasattr(self, "backup_drive_combo"):
            return
        try:
            drives = self.manager.list_drives()
        except Exception:
            drives = []
        current = self.backup_drive_combo.currentData() if self.backup_drive_combo.count() else None
        self.backup_drive_combo.blockSignals(True)
        self.backup_drive_combo.clear()
        for d in drives:
            if d.get("test_mode"):
                kind = "测试目标"
                name = Path(d["root"]).name
                display = f"测试目标  ·  {name}  ·  非真实存储卡"
            elif d.get("is_removable"):
                kind = "可移动"
                name = d.get("label") or "未命名"
                display = f"{d['root']}  ·  {kind}  ·  {name}"
            else:
                kind = "本地磁盘"
                name = d.get("label") or "未命名"
                display = f"{d['root']}  ·  {kind}  ·  {name}"
            self.backup_drive_combo.addItem(display, d["root"])
            self.backup_drive_combo.setItemData(
                self.backup_drive_combo.count() - 1, d["root"], Qt.ItemDataRole.ToolTipRole
            )
        desired = current if current in [d["root"] for d in drives] else None
        if desired is None:
            if self.selected_root in [d["root"] for d in drives]:
                desired = self.selected_root
            elif drives:
                preferred = next((d for d in drives if d.get("test_mode")), None) or next((d for d in drives if d.get("is_removable")), None)
                desired = preferred["root"] if preferred else None
        if desired is not None:
            idx = self.backup_drive_combo.findData(desired)
            if idx >= 0:
                self.backup_drive_combo.setCurrentIndex(idx)
        self.backup_drive_combo.blockSignals(False)
        self._update_rollback_button()

    def refresh_backups(self, select_id: str | None = None) -> None:
        if not hasattr(self, "backup_table"):
            return
        keep_id = select_id or self.selected_backup_id
        try:
            self.backups = self.manager.list_backups()
        except Exception as exc:
            self.backups = []
            self.backup_log.append_line(f"[错误] 读取备份列表失败：{exc}")
        self._refresh_backup_drives()
        self.backup_table.blockSignals(True)
        self.backup_table.clearSelection()
        self.backup_table.setRowCount(len(self.backups))
        selected_row = -1
        for r, b in enumerate(self.backups):
            status_text, kind = BACKUP_STATUS.get(b["status"], (b["status"], "neutral"))
            created = fmt_time(b.get("created_at", ""))[5:16] if b.get("created_at") else "—"
            values = [created, b.get("target_display", ""), str(b.get("file_count", 0)),
                      BACKUP_STATUS_SHORT.get(b["status"], status_text.split(" · ")[0])]
            for c, val in enumerate(values):
                item = QTableWidgetItem(val)
                item.setToolTip(f"完整时间：{fmt_time(b.get('created_at', ''))}\n状态：{status_text}\n资源版本：{b.get('payload_version', '')}")
                item.setData(Qt.ItemDataRole.UserRole, b.get("id"))
                if c == 2:
                    item.setTextAlignment(Qt.AlignmentFlag.AlignCenter)
                if c == 3:
                    item.setForeground(Qt.GlobalColor.darkGreen if kind == "success" else Qt.GlobalColor.darkYellow)
                self.backup_table.setItem(r, c, item)
            if b.get("id") == keep_id:
                selected_row = r
        self.backup_table.blockSignals(False)
        self.backup_count_label.setText(
            f"共 {len(self.backups)} 条备份；仅本工具真正写入时才会创建备份。" if self.backups
            else "还没有备份。第一次写入 SD 卡后会自动出现在这里。"
        )
        if selected_row >= 0:
            self.backup_table.selectRow(selected_row)
            self._on_backup_selection_changed()
        elif self.backups:
            self.backup_table.selectRow(0)
        else:
            self.selected_backup_id = None
            self.backup_detail = None
            self._show_empty_backup_detail()
        self._update_rollback_button()

    def _show_empty_backup_detail(self) -> None:
        if not hasattr(self, "backup_detail_title"):
            return
        self.backup_detail_title.setText("从左侧选择一条备份")
        self.backup_detail_meta.setText("这里会显示目标卡、资源版本、回滚文件和状态。")
        self.backup_entries.setPlainText("")
        self.rollback_btn.setEnabled(False)

    def _on_backup_selection_changed(self) -> None:
        rows = self.backup_table.selectionModel().selectedRows()
        if not rows:
            self.selected_backup_id = None
            self.backup_detail = None
            self._show_empty_backup_detail()
            return
        row = rows[0].row()
        item = self.backup_table.item(row, 0)
        if item is None:
            return
        backup_id = item.data(Qt.ItemDataRole.UserRole)
        if not backup_id:
            return
        self.selected_backup_id = backup_id
        try:
            self.backup_detail = self.manager.get_backup(backup_id)
        except Exception as exc:
            self.backup_detail = None
            self.backup_detail_title.setText("无法读取该备份")
            self.backup_detail_meta.setText(str(exc))
            self.backup_entries.setPlainText("")
            self.rollback_btn.setEnabled(False)
            return
        b = self.backup_detail
        status_text, kind = BACKUP_STATUS.get(b["status"], (b["status"], "neutral"))
        self.backup_detail_title.setText(f"{fmt_time(b.get('created_at', ''))[:16]}  ·  {b.get('payload_version', '')}")
        vol = b.get("volume", {})
        lines = [
            f"备份编号：{b['id']}",
            f"状态：{status_text}",
            f"写入目标：{b.get('target_display', '—')}",
            f"卷标 / 序列号：{vol.get('label') or '（无卷标）'} / {vol.get('serial') or '—'}",
            f"文件系统：{vol.get('filesystem') or '—'}",
            f"来源提交：{b.get('source_commit', '')}",
            f"文件变动：新增 {sum(1 for e in b['entries'] if not e['existed'])}，替换 {sum(1 for e in b['entries'] if e['existed'])}",
        ]
        if b.get("error"):
            lines.append(f"上次错误：{b['error']}")
        self.backup_detail_meta.setText("\n".join(lines))
        entry_lines = []
        for e in b["entries"]:
            if e["existed"]:
                entry_lines.append(f"恢复旧文件  {e['path']}  （{fmt_size(e.get('old_size'))}）")
            else:
                entry_lines.append(f"移除新增    {e['path']}  （{fmt_size(e.get('new_size'))}）")
        if not entry_lines:
            entry_lines = ["（本次没有需要回滚的文件）"]
        self.backup_entries.setPlainText("\n".join(entry_lines))
        self.backup_result_label.hide()
        self._update_rollback_button()

    def _update_rollback_button(self) -> None:
        if not hasattr(self, "rollback_btn"):
            return
        b = self.backup_detail
        target = self.backup_drive_combo.currentData() if self.backup_drive_combo.count() else None
        can = bool(
            b is not None and target and not self.rollback_busy
            and b.get("status") in ("committed", "applying", "recovery_required")
            and not (self.backup_table.isEnabled() is False)
        )
        self.rollback_btn.setEnabled(can and not self.rollback_busy)

    def do_rollback(self) -> None:
        if self._blocked_by_update("回滚存储卡"):
            return
        if self.rollback_busy or not self.selected_backup_id or self.backup_detail is None:
            return
        target = self.backup_drive_combo.currentData()
        if not target:
            QMessageBox.warning(self, "未选择回滚目标", "请先插入存储卡，并在上方组合框中选择目标盘符。")
            return
        backup_id = self.selected_backup_id
        allow_different = False
        try:
            plan = self.manager.plan_rollback(backup_id, target, allow_different_card=False)
        except ConflictError as exc:
            if "不是同一张卡" in str(exc):
                answer = QMessageBox.question(
                    self, "存储卡卷序列号不同",
                    "当前选择的存储卡与备份记录的卡不是同一张（卷序列号不同）。\n\n"
                    "通常应该插回原卡。只有你确定要把这次写入撤销到另一张卡时，才选择“是”。继续吗？",
                    QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
                    QMessageBox.StandardButton.No,
                )
                if answer != QMessageBox.StandardButton.Yes:
                    return
                allow_different = True
                try:
                    plan = self.manager.plan_rollback(backup_id, target, allow_different_card=True)
                except SDCardError as inner:
                    QMessageBox.warning(self, "无法回滚", str(inner))
                    return
            else:
                QMessageBox.warning(self, "无法回滚", str(exc))
                return
        except SDCardError as exc:
            QMessageBox.warning(self, "无法回滚", str(exc))
            return
        if plan["conflicts"]:
            QMessageBox.warning(
                self, "文件状态冲突，未执行回滚",
                "以下受管理文件在安装后被其他程序修改，本应用不会覆盖你的改动：\n\n"
                + "\n".join(f"• {p}" for p in plan["conflicts"])
                + "\n\n请确认这些文件是否需要保留；本应用没有删除或修改任何文件。",
            )
            return
        dlg = RollbackConfirmDialog(plan, self, allow_different_card=allow_different)
        if dlg.exec() != QDialog.DialogCode.Accepted:
            return
        self._start_rollback(backup_id, target, allow_different)

    def _start_rollback(self, backup_id: str, target: str, allow_different: bool) -> None:
        self.rollback_busy = True
        self.backup_table.setEnabled(False)
        self.backup_drive_combo.setEnabled(False)
        self.rollback_btn.setEnabled(False)
        self.backup_log.clear_log()
        self.backup_log.append_line(f"开始回滚备份 {backup_id} 到 {target} …")
        self.backup_result_label.setText("正在按备份回滚…请勿拔卡或关闭应用。")
        self.backup_result_label.setStyleSheet(f"color:{COLORS['primary']};")
        self.backup_result_label.show()
        thread = SDRollbackThread(self.manager, backup_id, target, allow_different_card=allow_different)
        self.rollback_thread = thread
        thread.log.connect(lambda s: self.backup_log.append_line(s))
        thread.succeeded.connect(self._on_rollback_done)
        thread.failed.connect(self._on_rollback_failed)
        thread.finished.connect(self._on_rollback_thread_finished)
        thread.start()

    def _on_rollback_thread_finished(self) -> None:
        if self.rollback_thread is not None:
            self.rollback_thread.deleteLater()
        self.rollback_thread = None

    def _on_rollback_done(self, result: dict[str, Any]) -> None:
        self.rollback_busy = False
        self.backup_table.setEnabled(True)
        self.backup_drive_combo.setEnabled(True)
        msg = f"回滚完成：{result.get('actions', 0)} 个文件已恢复到写入前状态。"
        self.backup_result_label.setText(msg)
        self.backup_result_label.setStyleSheet(f"color:{COLORS['success']};")
        self.backup_result_label.show()
        self.backup_log.append_line(msg)
        self.refresh_backups(select_id=result.get("backup_id"))
        self.refresh_drives(auto_select=False)
        self._update_sd_plan(self.selected_root, selection_changed=True)
        # Completion is already shown inline (result label + backup log);
        # a blocking modal here would only add friction and blocks UI tests.

    def _on_rollback_failed(self, message: str) -> None:
        self.rollback_busy = False
        self.backup_table.setEnabled(True)
        self.backup_drive_combo.setEnabled(True)
        self.backup_result_label.setText(f"回滚未完成：{message}")
        self.backup_result_label.setStyleSheet(f"color:{COLORS['danger']};")
        self.backup_result_label.show()
        self.backup_log.append_line(f"[失败] {message}")
        self.refresh_backups(select_id=self.selected_backup_id)
        self._report_error(
            "sd_rollback_failed", message, component="sd_manager", stage="sd_rollback",
            exc_type="RollbackError", user_facing_title="回滚未完成",
            extra_log=self._tail_ui_text(self.backup_log.toPlainText() if hasattr(self, "backup_log") else ""),
            context={"drive": str(self.selected_root or "")},
        )
        QMessageBox.warning(
            self, "回滚未完成",
            f"{message}\n\n如果只是中途失败或拔卡，已恢复的文件会自动跳过；重新插好卡后再次点击回滚即可续跑。"
            "如果提示文件冲突，请先确认冲突文件再处理。",
        )

    # ------------------------------------------------------------- close
    def closeEvent(self, event) -> None:  # noqa: N802 (Qt naming)
        if self._closing:
            event.accept()
            return
        if self.update_busy or (self.update_thread is not None and self.update_thread.isRunning()):
            QMessageBox.warning(
                self, "上游资源更新正在进行",
                "自动更新正在校验/替换应用私有的上游副本，请等几秒完成后再退出。"
                "这不影响相机和存储卡，但中途退出可能留下未完成的本地缓存。",
            )
            event.ignore()
            return
        if self.camera_busy:
            QMessageBox.warning(
                self, "相机操作正在进行",
                "相机工作器仍在运行。请等待操作完成；中途退出可能让写入停在半途。",
            )
            event.ignore()
            return
        if (self.sd_thread is not None and self.sd_thread.isRunning()) or \
                (self.rollback_thread is not None and self.rollback_thread.isRunning()):
            QMessageBox.warning(
                self, "写入/回滚正在进行",
                "存储卡操作尚未结束，现在关闭可能留下不完整状态。请等待完成后再退出。",
            )
            event.ignore()
            return
        for worker in list(self._sidecar_workers):
            try:
                worker.cancel()
            except Exception:
                pass
        if self.sidecar_session is not None:
            try:
                self.sidecar_session.shutdown()
            except Exception:
                pass
        self._save_settings()
        event.accept()
