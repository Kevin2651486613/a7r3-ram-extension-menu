from __future__ import annotations

from pathlib import Path
from typing import Callable

from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QColor, QFont, QTextCursor
from PySide6.QtWidgets import (
    QCheckBox,
    QFrame,
    QGraphicsDropShadowEffect,
    QHBoxLayout,
    QLabel,
    QPlainTextEdit,
    QProgressBar,
    QPushButton,
    QSizePolicy,
    QVBoxLayout,
    QWidget,
)

from .theme import COLORS, asset_path


def hrow(*widgets: QWidget, spacing: int = 8, stretch_at: int | None = None) -> QHBoxLayout:
    layout = QHBoxLayout()
    layout.setContentsMargins(0, 0, 0, 0)
    layout.setSpacing(spacing)
    for i, w in enumerate(widgets):
        if w is None:
            layout.addStretch(1)
        else:
            layout.addWidget(w, 1 if i == stretch_at else 0)
    return layout


def vbox(*widgets: QWidget, spacing: int = 10) -> QVBoxLayout:
    layout = QVBoxLayout()
    layout.setContentsMargins(0, 0, 0, 0)
    layout.setSpacing(spacing)
    for w in widgets:
        if w is None:
            layout.addStretch(1)
        else:
            layout.addWidget(w)
    return layout


def label(text: str, object_name: str = "", *, wrap: bool = False,
          alignment: Qt.AlignmentFlag | None = None) -> QLabel:
    lab = QLabel(text)
    if object_name:
        lab.setObjectName(object_name)
    if wrap:
        lab.setWordWrap(True)
    if alignment is not None:
        lab.setAlignment(alignment)
    return lab


class Card(QFrame):
    def __init__(self, parent: QWidget | None = None, *, object_name: str = "card",
                 margins: tuple[int, int, int, int] = (20, 18, 20, 18), spacing: int = 12):
        super().__init__(parent)
        self.setObjectName(object_name)
        self._layout = QVBoxLayout(self)
        self._layout.setContentsMargins(*margins)
        self._layout.setSpacing(spacing)
        if object_name in ("card", "statCard", "lutCard"):
            shadow = QGraphicsDropShadowEffect(self)
            shadow.setBlurRadius(28)
            shadow.setOffset(0, 8)
            shadow.setColor(QColor(22, 45, 85, 26))
            self.setGraphicsEffect(shadow)

    @property
    def body(self) -> QVBoxLayout:
        return self._layout


class Pill(QLabel):
    def __init__(self, text: str = "", kind: str = "neutral", parent: QWidget | None = None):
        super().__init__(text, parent)
        self.set_kind(kind)
        self.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.setSizePolicy(QSizePolicy.Policy.Maximum, QSizePolicy.Policy.Fixed)

    def set_kind(self, kind: str) -> None:
        mapping = {
            "info": "pillInfo", "success": "pillSuccess", "warning": "pillWarning",
            "danger": "pillDanger", "neutral": "pillNeutral",
        }
        self.setObjectName(mapping.get(kind, "pillNeutral"))
        self.style().unpolish(self)
        self.style().polish(self)


class StepCard(QFrame):
    def __init__(self, number: int, title: str, desc: str, parent: QWidget | None = None):
        super().__init__(parent)
        self.setObjectName("stepCard")
        self.setProperty("state", "todo")
        self.setMinimumHeight(104)
        shadow = QGraphicsDropShadowEffect(self)
        shadow.setBlurRadius(22)
        shadow.setOffset(0, 6)
        shadow.setColor(QColor(22, 45, 85, 22))
        self.setGraphicsEffect(shadow)
        outer = QVBoxLayout(self)
        outer.setContentsMargins(16, 14, 16, 14)
        outer.setSpacing(8)
        top = QHBoxLayout()
        top.setContentsMargins(0, 0, 0, 0)
        top.setSpacing(10)
        self._base_num = str(number)
        self.num = QLabel(self._base_num)
        self.num.setObjectName("stepNum")
        self.num.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.title = label(title, "stepTitle")
        top.addWidget(self.num, 0, Qt.AlignmentFlag.AlignTop)
        top.addWidget(self.title, 1, Qt.AlignmentFlag.AlignVCenter)
        outer.addLayout(top)
        self.desc = label(desc, "stepDesc", wrap=True)
        self.desc.setWordWrap(True)
        outer.addWidget(self.desc)
        outer.addStretch(1)

    def set_state(self, state: str) -> None:
        self.setProperty("state", state)
        for w in (self, self.num, self.title, self.desc):
            w.style().unpolish(w)
            w.style().polish(w)
            w.update()
        self.num.setText("✓" if state == "done" else self._base_num)


class DriveRow(QPushButton):
    """A checkable card row for a detected drive. Child labels are mouse-
    transparent so the entire row behaves as one accessible button."""

    def __init__(self, drive: dict, parent: QWidget | None = None):
        super().__init__(parent)
        self.drive = drive
        self.setObjectName("driveRow")
        self.setCheckable(True)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        layout = QHBoxLayout(self)
        layout.setContentsMargins(12, 10, 14, 10)
        layout.setSpacing(12)
        letter_text = "SD" if drive.get("test_mode") else str(drive.get("letter", "?"))[:2]
        letter = label(letter_text, "driveLetter", alignment=Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(letter)
        center = QVBoxLayout()
        center.setContentsMargins(0, 0, 0, 0)
        center.setSpacing(3)
        if drive.get("test_mode"):
            name = "自动化测试目标 · " + Path(drive.get("root", "")).name
        else:
            name = drive.get("label") or ("可移动存储卡" if drive.get("is_removable") else "本地磁盘")
        name_lab = label(name, "driveName")
        name_lab.setToolTip(drive.get("root", ""))
        name_lab.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents, True)
        center.addWidget(name_lab)
        try:
            free_gb = drive.get("free_bytes", 0) / (1024 ** 3)
            total_gb = drive.get("total_bytes", 0) / (1024 ** 3)
            capacity = f"{free_gb:.1f} GB 可用 / {total_gb:.1f} GB"
        except Exception:
            capacity = ""
        fs = drive.get("filesystem") or "未知文件系统"
        root = drive.get("root", "")
        if drive.get("test_mode"):
            meta_text = f"测试文件夹  ·  {capacity}  ·  不会写入真实存储卡"
        else:
            meta_text = f"{root}   ·   {fs}   ·   {capacity}"
        meta = label(meta_text, "driveMeta")
        meta.setToolTip(root)
        meta.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents, True)
        center.addWidget(meta)
        layout.addLayout(center, 1)
        if drive.get("test_mode"):
            kind, obj = "测试目标", "driveTypeTest"
        elif drive.get("is_removable"):
            kind, obj = "可移动存储", "driveTypeRemovable"
        else:
            kind, obj = "本地磁盘 · 需确认", "driveTypeFixed"
        chip = label(kind, obj, alignment=Qt.AlignmentFlag.AlignCenter)
        chip.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents, True)
        layout.addWidget(chip, 0, Qt.AlignmentFlag.AlignVCenter)
        for child in self.findChildren(QLabel):
            child.setAttribute(Qt.WidgetAttribute.WA_TransparentForMouseEvents, True)


class LogBox(QPlainTextEdit):
    def __init__(self, parent: QWidget | None = None, *, min_height: int = 150):
        super().__init__(parent)
        self.setObjectName("logBox")
        self.setReadOnly(True)
        self.setMinimumHeight(min_height)
        self.setLineWrapMode(QPlainTextEdit.LineWrapMode.NoWrap)
        self.setFont(QFont("Cascadia Mono", 9))
        self._empty_text = "等待操作…"
        self.setPlaceholderText(self._empty_text)

    def append_line(self, text: str) -> None:
        self.appendPlainText(text.rstrip())
        bar = self.verticalScrollBar()
        bar.setValue(bar.maximum())

    def clear_log(self) -> None:
        self.clear()


class Banner(QFrame):
    """Inline info/warning/success message with optional action button."""

    def __init__(self, kind: str = "info", title: str = "", text: str = "",
                 parent: QWidget | None = None, *, action_text: str | None = None,
                 action_callback: Callable[[], None] | None = None):
        super().__init__(parent)
        self.setObjectName({
            "info": "infoPanel", "success": "successPanel", "warning": "warningPanel",
            "danger": "dangerPanel", "neutral": "neutralPanel",
        }.get(kind, "neutralPanel"))
        layout = QHBoxLayout(self)
        layout.setContentsMargins(14, 11, 14, 11)
        layout.setSpacing(12)
        text_col = QVBoxLayout()
        text_col.setContentsMargins(0, 0, 0, 0)
        text_col.setSpacing(3)
        self.title_lab = label(title, "panelTitle", wrap=True)
        self.text_lab = label(text, "panelText", wrap=True)
        self.text_lab.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.text_lab.setVisible(bool(text))
        text_col.addWidget(self.title_lab)
        text_col.addWidget(self.text_lab)
        layout.addLayout(text_col, 1)
        self.action_button: QPushButton | None = None
        if action_text and action_callback:
            self.action_button = QPushButton(action_text)
            self.action_button.setObjectName("secondaryButton")
            self.action_button.setCursor(Qt.CursorShape.PointingHandCursor)
            self.action_button.clicked.connect(action_callback)
            layout.addWidget(self.action_button, 0, Qt.AlignmentFlag.AlignVCenter)
        self._args = (action_text, action_callback)

    def set_text(self, title: str, text: str = "") -> None:
        self.title_lab.setText(title)
        self.text_lab.setText(text)
        self.text_lab.setVisible(bool(text))

    def set_action(self, text: str, callback: Callable[[], None]) -> None:
        if self.action_button is None:
            self.action_button = QPushButton(text)
            self.action_button.setObjectName("secondaryButton")
            self.action_button.setCursor(Qt.CursorShape.PointingHandCursor)
            self.layout().addWidget(self.action_button, 0, Qt.AlignmentFlag.AlignVCenter)
        self.action_button.setText(text)
        try:
            self.action_button.clicked.disconnect()
        except Exception:
            pass
        self.action_button.clicked.connect(callback)
        self.action_button.show()


class InlineProgress(QWidget):
    def __init__(self, parent: QWidget | None = None):
        super().__init__(parent)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(5)
        self.text = label("", "sectionSub")
        self.bar = QProgressBar()
        self.bar.setRange(0, 100)
        self.bar.setValue(0)
        layout.addWidget(self.text)
        layout.addWidget(self.bar)
        self.hide()

    def start(self, maximum: int = 0, text: str = "正在准备…") -> None:
        self.text.setText(text)
        if maximum > 0:
            self.bar.setRange(0, maximum)
            self.bar.setValue(0)
        else:
            self.bar.setRange(0, 0)
        self.show()

    def update_progress(self, done: int, total: int, text: str = "") -> None:
        if total > 0:
            self.bar.setRange(0, total)
            self.bar.setValue(min(done, total))
        if text:
            self.text.setText(text)

    def finish(self) -> None:
        self.bar.setRange(0, 100)
        self.bar.setValue(100)
        self.hide()


class LutDropArea(QFrame):
    """Drag-and-drop target for .cube files or folders."""

    filesDropped = Signal(list)
    clicked = Signal()

    def __init__(self, parent: QWidget | None = None):
        super().__init__(parent)
        self.setObjectName("lutDropArea")
        self.setAcceptDrops(True)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setMinimumHeight(132)
        self.setStyleSheet(
            "#lutDropArea { background: #F6FAFF; border: 2px dashed #9DBBE0; border-radius: 12px; }"
            "#lutDropArea:hover { background: #EEF6FF; border-color: #1761BF; }"
        )
        layout = QVBoxLayout(self)
        layout.setContentsMargins(18, 16, 18, 16)
        layout.setSpacing(6)
        title = label("把 .cube 文件拖到这里", "panelTitle", alignment=Qt.AlignmentFlag.AlignCenter)
        sub = label("支持一次拖入多个 .cube 文件或整个文件夹；也可以点击这里选择文件", "sectionSub",
                    wrap=True, alignment=Qt.AlignmentFlag.AlignCenter)
        hint = label("自动识别 std / slog2 / slog3 / hlg，转换为 A7R3 ZPLOOK01 风格包", "sectionSub",
                     wrap=True, alignment=Qt.AlignmentFlag.AlignCenter)
        layout.addStretch(1)
        layout.addWidget(title)
        layout.addWidget(sub)
        layout.addWidget(hint)
        layout.addStretch(1)

    def dragEnterEvent(self, event) -> None:  # noqa: N802 (Qt naming)
        if event.mimeData().hasUrls():
            event.acceptProposedAction()
        else:
            event.ignore()

    def dropEvent(self, event) -> None:  # noqa: N802
        paths = [u.toLocalFile() for u in event.mimeData().urls() if u.isLocalFile()]
        if paths:
            self.filesDropped.emit(paths)
            event.acceptProposedAction()
        else:
            event.ignore()

    def mousePressEvent(self, event) -> None:  # noqa: N802
        if event.button() == Qt.MouseButton.LeftButton:
            self.clicked.emit()
        super().mousePressEvent(event)
