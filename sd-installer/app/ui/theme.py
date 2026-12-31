from __future__ import annotations

from pathlib import Path

from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QFont, QIcon, QPainter, QPixmap
from PySide6.QtSvg import QSvgRenderer

from ..core import runtime

COLORS = {
    "bg": "#F2F6FC",
    "surface": "#FFFFFF",
    "surface_alt": "#F8FAFE",
    "border": "#E3EBF6",
    "text": "#101C31",
    "muted": "#65758D",
    "subtle": "#8A98AE",
    "primary": "#2E6BF2",
    "primary_hover": "#1F5CE0",
    "primary_pressed": "#1848BC",
    "primary_soft": "#EDF4FF",
    "success": "#0F9D78",
    "success_soft": "#E9F9F3",
    "warning": "#C47A0A",
    "warning_soft": "#FFF7E8",
    "danger": "#DE4350",
    "danger_hover": "#C5313F",
    "danger_soft": "#FFF1F3",
    "sidebar": "#081527",
    "sidebar_soft": "#10233F",
}


def asset_path(name: str) -> Path:
    return runtime.bundle_root() / "assets" / name


def logo_pixmap(size: int = 48) -> QPixmap:
    svg = asset_path("logo.svg")
    pix = QPixmap(size, size)
    pix.fill(Qt.GlobalColor.transparent)
    if svg.is_file():
        renderer = QSvgRenderer(str(svg))
        painter = QPainter(pix)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
        renderer.render(painter)
        painter.end()
    else:
        painter = QPainter(pix)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
        painter.setBrush(QColor(COLORS["primary"]))
        painter.setPen(Qt.PenStyle.NoPen)
        painter.drawRoundedRect(0, 0, size, size, 12, 12)
        painter.setPen(QColor("white"))
        painter.setFont(QFont("Segoe UI", int(size * 0.42), QFont.Weight.Bold))
        painter.drawText(pix.rect(), Qt.AlignmentFlag.AlignCenter, "A7")
        painter.end()
    return pix


def app_icon() -> QIcon:
    icon = QIcon()
    for s in (16, 24, 32, 48, 64, 128, 256):
        icon.addPixmap(logo_pixmap(s))
    return icon


STYLE = r"""
* {
    font-family: "Microsoft YaHei UI", "Segoe UI", "Segoe UI Emoji";
    font-size: 13px;
    color: #101C31;
}
QMainWindow, QWidget#root {
    background: #EEF3FA;
}
QWidget#pageRoot {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1,
                                stop: 0 #F8FAFE, stop: 0.55 #F2F6FC, stop: 1 #ECF2FB);
}
QScrollArea {
    border: none;
    background: transparent;
}
QScrollArea > QWidget > QWidget {
    background: transparent;
}

/* ------------------------------------------------------------- sidebar */
QFrame#sidebar {
    background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1,
                                stop: 0 #071324, stop: 0.52 #0B1C33, stop: 1 #102846);
    border: none;
    border-right: 1px solid #1C3658;
}
QLabel#brandTitle {
    color: #FFFFFF;
    font-size: 19px;
    font-weight: 700;
}
QLabel#brandSub {
    color: #8AA6C9;
    font-size: 11px;
}
QLabel#sidebarVersionBadge {
    color: #CFE8FF;
    background: rgba(92, 168, 255, 0.16);
    border: 1px solid #2B527E;
    border-radius: 8px;
    padding: 2px 7px;
    font-size: 10px;
    font-weight: 700;
}
QPushButton#navButton {
    text-align: left;
    padding: 11px 14px;
    border: 1px solid transparent;
    border-radius: 12px;
    color: #A9BDD8;
    background: transparent;
    font-size: 14px;
}
QPushButton#navButton:hover {
    background: #132B47;
    color: #FFFFFF;
}
QPushButton#navButton[active="true"] {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0, stop: 0 #1C3C65, stop: 1 #173153);
    color: #FFFFFF;
    border: 1px solid #2E5788;
    border-left: 3px solid #63B7FF;
    font-weight: 700;
}
QFrame#sidebarCard {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #132E4E, stop: 1 #0E2039);
    border: 1px solid #26466B;
    border-radius: 14px;
}
QLabel#sidebarCardLabel {
    color: #9AB4D8;
    font-size: 11px;
    font-weight: 600;
}
QLabel#sidebarCardValue {
    color: #FFFFFF;
    font-size: 14px;
    font-weight: 700;
}
QLabel#sidebarCardMeta {
    color: #8BA7CA;
    font-size: 11px;
}
QPushButton#sidebarLink {
    background: transparent;
    border: none;
    border-radius: 8px;
    color: #9BCBFF;
    text-align: left;
    padding: 6px 10px;
    font-size: 12px;
}
QPushButton#sidebarLink:hover {
    background: #132D4C;
    color: #DCEFFF;
}

/* -------------------------------------------------------------- header */
QFrame#headerAccent {
    background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1, stop: 0 #4C8DFF, stop: 1 #2BC4D4);
    border-radius: 2px;
}
QLabel#pageTitle {
    font-size: 26px;
    font-weight: 700;
    color: #0F1D35;
}
QLabel#pageSubtitle {
    font-size: 13px;
    color: #6A7A92;
}
QLabel#sectionTitle {
    font-size: 16px;
    font-weight: 700;
    color: #13223C;
}
QLabel#sectionSub {
    font-size: 12px;
    color: #74859D;
}
QLabel#muted { color: #74859D; }
QLabel#tiny { font-size: 11px; color: #8896AB; }
QLabel#valueLabel {
    font-size: 20px;
    font-weight: 700;
    color: #13223C;
}
QLabel#mono {
    font-family: "Cascadia Mono", "Consolas";
    font-size: 12px;
    color: #34455F;
}

/* --------------------------------------------------------------- cards */
QFrame#card, QFrame#statCard, QFrame#lutCard {
    background: #FFFFFF;
    border: 1px solid #E2EAF6;
    border-radius: 18px;
}
QFrame#card:hover { border-color: #CFDFF5; }
QFrame#statCard {
    border-top: 3px solid #5B9BF2;
}
QFrame#lutCard {
    border-top: 3px solid #5B9BF2;
}
QFrame#lutCard:hover {
    border-color: #A8C8F5;
    background: #FBFDFF;
}
QFrame#softCard {
    background: #F8FBFF;
    border: 1px solid #DDE8F6;
    border-radius: 14px;
}
QFrame#hero {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1,
                                stop: 0 #0B1B37, stop: 0.52 #133C72, stop: 1 #1C6C9E);
    border: 1px solid #2B5B89;
    border-radius: 20px;
}
QLabel#heroTag {
    color: #A4D8FF;
    font-size: 11px;
    font-weight: 700;
    letter-spacing: 1px;
}
QLabel#heroTitle {
    color: #FFFFFF;
    font-size: 26px;
    font-weight: 700;
}
QLabel#heroText {
    color: #D0E0F4;
    font-size: 13px;
}
QLabel#heroNote {
    color: #9EC2E7;
    font-size: 11px;
}
QFrame#heroStat {
    background: rgba(255, 255, 255, 26);
    border: 1px solid rgba(255, 255, 255, 50);
    border-radius: 14px;
}
QLabel#heroStatValue { color: #FFFFFF; font-size: 19px; font-weight: 700; }
QLabel#heroStatLabel { color: #B2CDEA; font-size: 11px; }

/* ------------------------------------------------------------- buttons */
QPushButton#primaryButton {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0, stop: 0 #3276FF, stop: 1 #1D5AE8);
    color: #FFFFFF;
    border: none;
    border-radius: 11px;
    padding: 11px 18px;
    font-size: 14px;
    font-weight: 700;
}
QPushButton#primaryButton:hover {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0, stop: 0 #4A88FF, stop: 1 #2A66F0);
}
QPushButton#primaryButton:pressed { background: #1848BC; }
QPushButton#primaryButton:disabled {
    background: #C7D6EC;
    color: #F4F8FD;
}
QPushButton#secondaryButton {
    background: #FFFFFF;
    color: #1B3556;
    border: 1px solid #D4E1F1;
    border-radius: 11px;
    padding: 10px 16px;
    font-weight: 600;
}
QPushButton#secondaryButton:hover { background: #F4F8FF; border-color: #A9C6EF; }
QPushButton#secondaryButton:pressed { background: #E7F1FD; }
QPushButton#secondaryButton:disabled { color: #A7B3C4; background: #F8FAFD; border-color: #E7EDF5; }
QPushButton#linkButton {
    background: transparent;
    border: none;
    border-radius: 7px;
    color: #2E6BF2;
    padding: 6px 7px;
    font-weight: 600;
}
QPushButton#linkButton:hover { background: #EDF4FF; color: #1F5CE0; }
QPushButton#dangerButton {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0, stop: 0 #E85764, stop: 1 #D33A48);
    color: #FFFFFF;
    border: none;
    border-radius: 11px;
    padding: 10px 16px;
    font-weight: 700;
}
QPushButton#dangerButton:hover { background: #BF2D36; }
QPushButton#dangerButton:disabled { background: #E7C4C7; color: #FFF8F8; }
QPushButton#warningButton {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0, stop: 0 #D8931B, stop: 1 #B87506);
    color: #FFFFFF;
    border: none;
    border-radius: 11px;
    padding: 10px 16px;
    font-weight: 700;
}
QPushButton#warningButton:hover { background: #A86706; }
QPushButton#warningButton:disabled { background: #E7D3B2; color: #FFFBF3; }

/* ---------------------------------------------------------- step cards */
QFrame#stepCard {
    background: #FFFFFF;
    border: 1px solid #E2EAF6;
    border-radius: 16px;
}
QFrame#stepCard[state="active"] { border: 1px solid #73A9FF; background: #F5FAFF; }
QFrame#stepCard[state="done"] { border: 1px solid #A6DDCC; background: #F3FCF8; }
QLabel#stepNum {
    min-width: 32px; max-width: 32px;
    min-height: 32px; max-height: 32px;
    border-radius: 16px;
    background: #EDF2FA;
    color: #566882;
    font-weight: 700;
    font-size: 13px;
    qproperty-alignment: AlignCenter;
}
QFrame#stepCard[state="active"] QLabel#stepNum { background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #4B8DFF, stop: 1 #2E6BF2); color: #FFFFFF; }
QFrame#stepCard[state="done"] QLabel#stepNum { background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #2BC39A, stop: 1 #0F9D78); color: #FFFFFF; }
QLabel#stepTitle { font-size: 14px; font-weight: 700; color: #13223C; }
QLabel#stepDesc { font-size: 12px; color: #74859D; }

/* ----------------------------------------------------------- drive rows */
QPushButton#driveRow {
    background: #FFFFFF;
    border: 1px solid #E2EAF6;
    border-radius: 14px;
    padding: 0;
    text-align: left;
    min-height: 70px;
}
QPushButton#driveRow:hover { background: #F7FAFF; border-color: #B5D0F4; }
QPushButton#driveRow:checked { background: #F0F7FF; border: 1px solid #4B8DFF; }
QLabel#driveLetter {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #1A3E69, stop: 1 #0E2748);
    color: #FFFFFF;
    border-radius: 12px;
    font-size: 17px;
    font-weight: 700;
    qproperty-alignment: AlignCenter;
    min-width: 46px; max-width: 46px;
    min-height: 44px; max-height: 44px;
}
QPushButton#driveRow:checked QLabel#driveLetter { background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #4B8DFF, stop: 1 #2E6BF2); }
QLabel#driveName { font-size: 14px; font-weight: 700; color: #13223C; }
QLabel#driveMeta { font-size: 12px; color: #74859D; }
QLabel#driveTypeRemovable {
    background: #E8F7F1; color: #0D8665; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700;
}
QLabel#driveTypeFixed {
    background: #FFF6E5; color: #A46707; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700;
}
QLabel#driveTypeTest {
    background: #EFEAFE; color: #6C47CE; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700;
}

/* ---------------------------------------------------------------- pills */
QLabel#pillInfo { background: #EAF3FF; color: #1D5FCC; border: 1px solid #CFE2FF; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700; }
QLabel#pillSuccess { background: #E8F7F1; color: #0D8665; border: 1px solid #BEE6D8; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700; }
QLabel#pillWarning { background: #FFF6E5; color: #A46707; border: 1px solid #F0D7A8; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700; }
QLabel#pillDanger { background: #FFF0F1; color: #C32F39; border: 1px solid #F1C7CB; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700; }
QLabel#pillNeutral { background: #EDF2F9; color: #52627B; border: 1px solid #DDE6F1; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 700; }

/* --------------------------------------------------------------- panels */
QFrame#infoPanel { background: #EEF6FF; border: 1px solid #D0E3FB; border-radius: 14px; }
QFrame#successPanel { background: #EAF9F3; border: 1px solid #B9E4D4; border-radius: 14px; }
QFrame#warningPanel { background: #FFF8EA; border: 1px solid #F0D7A8; border-radius: 14px; }
QFrame#dangerPanel { background: #FFF2F3; border: 1px solid #F1C9CD; border-radius: 14px; }
QFrame#neutralPanel { background: #F8FAFE; border: 1px solid #E2EAF6; border-radius: 14px; }
QLabel#panelTitle { font-weight: 700; font-size: 13px; color: #13223C; }
QLabel#panelText { font-size: 12px; color: #4B5D78; }

/* -------------------------------------------------------------- controls */
QProgressBar {
    background: #E6EEF8;
    border: none;
    border-radius: 4px;
    min-height: 8px;
    max-height: 8px;
    text-align: center;
    color: transparent;
}
QProgressBar::chunk { background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0, stop: 0 #3276FF, stop: 1 #2BC4D4); border-radius: 4px; }
QComboBox {
    background: #FCFDFF;
    border: 1px solid #D4E1F1;
    border-radius: 10px;
    padding: 9px 12px;
    min-height: 20px;
    color: #13223C;
}
QComboBox:hover { border-color: #8FB9F1; }
QComboBox:focus { border: 2px solid #5B9BF2; padding: 8px 11px; }
QComboBox::drop-down { border: none; width: 28px; }
QComboBox QAbstractItemView {
    background: #FFFFFF;
    border: 1px solid #D4E1F1;
    selection-background-color: #EAF3FF;
    selection-color: #13223C;
    padding: 5px;
    outline: 0;
}
QLineEdit, QPlainTextEdit, QTextBrowser, QSpinBox {
    background: #FCFDFF;
    border: 1px solid #D4E1F1;
    border-radius: 10px;
    padding: 9px 11px;
    selection-background-color: #BFD9FF;
    color: #13223C;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextBrowser:focus { border: 2px solid #5B9BF2; padding: 8px 10px; }
QPlainTextEdit#logBox {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #0A1527, stop: 1 #0E1D33);
    color: #D2E2F5;
    border: 1px solid #1F3859;
    border-radius: 14px;
    font-family: "Cascadia Mono", "Consolas", "Microsoft YaHei UI";
    font-size: 12px;
    padding: 12px;
}
QTextBrowser#manualBrowser {
    background: #FFFFFF;
    border: 1px solid #E2EAF6;
    border-radius: 18px;
    padding: 24px 28px;
    color: #2A3950;
}
QCheckBox { spacing: 8px; color: #33445D; }
QCheckBox::indicator { width: 18px; height: 18px; }
QCheckBox::indicator:unchecked {
    border: 1px solid #AFC0D6; border-radius: 5px; background: #FFFFFF;
}
QCheckBox::indicator:checked {
    border: 1px solid #2E6BF2; border-radius: 5px; background: #2E6BF2;
    image: url("__CHECK_ICON__");
}
QCheckBox:disabled { color: #A7B3C4; }

/* --------------------------------------------------------------- tables */
QTableWidget {
    background: #FFFFFF;
    alternate-background-color: #FAFCFF;
    border: 1px solid #E6EEF8;
    border-radius: 12px;
    gridline-color: #EEF3FA;
    selection-background-color: #EAF3FF;
    selection-color: #13223C;
    outline: none;
}
QTableWidget::item { padding: 9px 10px; border-bottom: 1px solid #EEF3FA; }
QTableWidget::item:selected { background: #EAF3FF; color: #13223C; }
QHeaderView::section {
    background: #F4F8FD;
    color: #5F718A;
    border: none;
    border-bottom: 1px solid #E2EAF6;
    padding: 10px 10px;
    font-size: 11px;
    font-weight: 700;
}
QTableCornerButton::section { background: #F4F8FD; border: none; }

/* -------------------------------------------------------------- dialogs */
QDialog { background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 1, stop: 0 #F7FAFE, stop: 1 #EDF3FB); }
QFrame#dialogCard { background: #FFFFFF; border: 1px solid #DCE7F5; border-radius: 20px; }
QLabel#dialogTitle { font-size: 20px; font-weight: 700; color: #101D35; }
QLabel#dialogBody { font-size: 13px; color: #43556F; }
QLabel#dialogError { color: #C5303A; font-size: 12px; }
QLabel#dialogHint { color: #75859C; font-size: 12px; }

/* ----------------------------------------------------------- scrollbars */
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #C3D3E8; border-radius: 4px; min-height: 28px; }
QScrollBar::handle:vertical:hover { background: #9DB8D8; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { background: transparent; height: 10px; }
QScrollBar::handle:horizontal { background: #C3D3E8; border-radius: 4px; min-width: 28px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
QToolTip {
    background: #0F2038;
    color: #FFFFFF;
    border: 1px solid #2B4B70;
    padding: 6px 8px;
}
"""
