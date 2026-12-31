from __future__ import annotations

from typing import Any

from PySide6.QtCore import Qt
from PySide6.QtWidgets import (
    QCheckBox,
    QDialog,
    QFrame,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPlainTextEdit,
    QPushButton,
    QScrollArea,
    QSizePolicy,
    QVBoxLayout,
    QWidget,
)

from .widgets import Banner, label


class BaseDialog(QDialog):
    def __init__(self, parent: QWidget | None, title: str, *, width: int = 640):
        super().__init__(parent)
        self.setWindowTitle(title)
        self.setModal(True)
        self.setMinimumWidth(width)
        self.setWindowFlags(self.windowFlags() & ~Qt.WindowType.WindowContextHelpButtonHint)
        outer = QVBoxLayout(self)
        outer.setContentsMargins(16, 16, 16, 16)
        outer.setSpacing(0)
        self.card = QFrame()
        self.card.setObjectName("dialogCard")
        self.card_layout = QVBoxLayout(self.card)
        self.card_layout.setContentsMargins(24, 22, 24, 20)
        self.card_layout.setSpacing(14)
        outer.addWidget(self.card)
        self.title_lab = label(title, "dialogTitle", wrap=True)
        self.title_lab.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)
        self.card_layout.addWidget(self.title_lab)
        self.body = QVBoxLayout()
        self.body.setContentsMargins(0, 0, 0, 0)
        self.body.setSpacing(10)
        self.card_layout.addLayout(self.body)
        self.footer = QHBoxLayout()
        self.footer.setContentsMargins(0, 6, 0, 0)
        self.footer.setSpacing(10)
        self.card_layout.addLayout(self.footer)

    def add_footer_stretch(self) -> None:
        self.footer.addStretch(1)

    def add_cancel(self, text: str = "取消") -> QPushButton:
        btn = QPushButton(text)
        btn.setObjectName("secondaryButton")
        btn.setCursor(Qt.CursorShape.PointingHandCursor)
        btn.clicked.connect(self.reject)
        self.footer.addWidget(btn)
        return btn

    def add_confirm(self, text: str, object_name: str = "primaryButton") -> QPushButton:
        btn = QPushButton(text)
        btn.setObjectName(object_name)
        btn.setCursor(Qt.CursorShape.PointingHandCursor)
        btn.clicked.connect(self.accept)
        self.footer.addWidget(btn)
        return btn


class SDConfirmDialog(BaseDialog):
    def __init__(self, plan: dict[str, Any], parent: QWidget | None = None):
        super().__init__(parent, "写入存储卡确认", width=660)
        ops = plan["operations"]
        added = sum(1 for o in ops if o["action"] == "add")
        updated = sum(1 for o in ops if o["action"] == "update")
        unchanged = len(plan["unchanged"])
        self._fixed_unconfirmed = bool(
            plan["target"].get("drive_type") == "fixed" and not plan.get("test_mode")
        )

        target_label = label(plan["target_display"], "valueLabel", wrap=True)
        self.body.addWidget(target_label)
        summary = (
            f"新增 {added} 个文件，更新 {updated} 个文件，无需改动 {unchanged} 个。"
            if ops else
            "卡上受管理的文件已经与随包版本完全一致，无需写入，只做完整性校验。"
        )
        self.body.addWidget(label(summary, "dialogBody", wrap=True))
        self.body.addWidget(Banner(
            "info", "写入前会自动备份，写入后再校验",
            "只处理 A7R3EXT/ 和随包的 3 个 LUT 文件；不会格式化存储卡，也不会删除照片、其他 LUT、"
            "CONFIG.CFG、DCAL.CFG、DEXP_IDX.TXT 或快门音效。若写入失败，会自动回退本次改动。",
        ))
        if ops:
            preview = QPlainTextEdit()
            preview.setReadOnly(True)
            preview.setMaximumHeight(150)
            preview.setLineWrapMode(QPlainTextEdit.LineWrapMode.NoWrap)
            names = [f"{'新增' if o['action'] == 'add' else '更新'}  {o['path']}" for o in ops]
            if plan["unchanged"]:
                names += ["", f"保持原样 {unchanged} 个文件："]
                names += [f"       {u['path']}" for u in plan["unchanged"]]
            preview.setPlainText("\n".join(names))
            self.body.addWidget(preview)

        self._checkbox: QCheckBox | None = None
        if self._fixed_unconfirmed:
            self.body.addWidget(Banner(
                "warning", "你选择的是本地磁盘，不是可移动存储设备",
                "有些读卡器会把存储卡识别成固定磁盘；但若你选错盘符，可能把文件写进电脑自己的硬盘。"
                "请再次打开“此电脑”核对盘符和容量。测试目标不会出现此提示。",
            ))
            self._checkbox = QCheckBox("我确认它确实是相机的存储卡，盘符选择无误")
            self.body.addWidget(self._checkbox)
        elif plan.get("test_mode"):
            self.body.addWidget(Banner(
                "warning", "当前为自动化测试模式",
                "目标是一个文件夹，不是真实存储卡；测试数据只用于验证写入、校验和回滚流程。",
            ))

        self.add_footer_stretch()
        self.add_cancel("取消")
        self.confirm_btn = self.add_confirm("确认写入 SD 卡" if ops else "校验并完成")
        if self._checkbox is not None:
            self.confirm_btn.setEnabled(False)
            self._checkbox.toggled.connect(self.confirm_btn.setEnabled)


class CameraConfirmDialog(BaseDialog):
    """Double authorization for camera flash writes.

    The confirmation phrase is deliberately separate from the risk checkbox.
    Nothing is sent to the worker until `exec()` returns Accepted.
    """

    PHRASES = {"install": "确认固化", "restore": "确认回滚"}

    def __init__(self, action: str, parent: QWidget | None = None):
        if action not in ("install", "restore"):
            raise ValueError("unsupported camera action")
        title = "写入相机固化入口" if action == "install" else "回滚相机固化入口"
        super().__init__(parent, title, width=680)
        self.action = action
        self.skip_backup = False
        self.reboot = False
        self.approved_flash = False

        self.body.addWidget(Banner(
            "danger", "高风险 · 仅限 Sony ILCE-7RM3（A7R3）固件 v3.10",
            "本操作会修改相机内部存储，存在无法开机（变砖）、数据丢失、失去官方保修的风险。"
            "请使用电量 50% 以上的电池，保持 USB 连接稳定；过程中切勿断电、拔线或强行关机。"
            "其他机型或固件版本一律不要操作。",
        ))

        details = []
        if action == "install":
            details = [
                "• 在相机 /etc（nflasha10 分区）写入或原子升级 A7R3PRE.SO，并启用 /etc/ld.so.preload。",
                "• 备份并清零 /dev/nflasha5 头部 64 字节，禁用 WBI 休眠快启（仅前 64 字节，不动整个分区）。",
                "• 自动先完整备份 nflasha10，并执行 RAM-only 预加载自检；任一失败则中止，不写闪存。",
                "• 写入后逐项回读 MD5 校验。之后更新插件只改 SD 卡，无需再次刷写入口。",
                "• 完成并冷启动后，仍需在相机菜单点「一键注入」才会加载；不是开机自动执行。",
                "• 回滚入口不会把 nflasha5 恢复为原来的 WBI 头（保持全零以继续冷启动）。",
                "• 本机旧记录曾提到清零 WBI 头后出现冷启动异常；如相机目前状态不稳定，请勿继续。",
            ]
        else:
            details = [
                "• 删除相机 /etc/ld.so.preload 与 /etc/A7R3PRE.SO，撤销开机预加载入口。",
                "• 不会删除存储卡上的照片、插件或 CONFIG.CFG，也不会还原 nflasha5 头部。",
                "• 完成后需彻底冷重启相机，使修改后的启动流程生效。",
                "• 如果相机目前已经无法进入服务模式，本应用的软件回滚可能也无法执行。",
            ]
        detail_lab = label("\n".join(details), "dialogBody", wrap=True)
        detail_lab.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.body.addWidget(detail_lab)

        self.ack = QCheckBox(
            "我已阅读并了解上述风险，确认仅对 A7R3 v3.10 操作，后果自负"
        )
        self.body.addWidget(self.ack)

        self.skip_box: QCheckBox | None = None
        self.reboot_box: QCheckBox | None = None
        if action == "install":
            self.skip_box = QCheckBox("跳过 nflasha10 全盘备份（已有有效备份时；不推荐）")
            self.body.addWidget(self.skip_box)
            self.reboot_box = QCheckBox("写入成功后立即冷重启相机（发送 /bin/busybox reboot）")
            self.body.addWidget(self.reboot_box)

        phrase = self.PHRASES[action]
        self.phrase_row = QHBoxLayout()
        self.phrase_row.setContentsMargins(0, 2, 0, 0)
        self.phrase_row.setSpacing(10)
        self.phrase_row.addWidget(label(f"再次输入「{phrase}」以授权：", "dialogBody"))
        self.phrase_input = QLineEdit()
        self.phrase_input.setPlaceholderText(phrase)
        self.phrase_input.setMinimumWidth(170)
        self.phrase_row.addWidget(self.phrase_input, 1)
        self.body.addLayout(self.phrase_row)

        self.add_footer_stretch()
        self.add_cancel("取消")
        self.confirm_btn = self.add_confirm(
            "确认写入相机" if action == "install" else "确认回滚相机",
            object_name="dangerButton",
        )
        self.confirm_btn.setEnabled(False)
        self.ack.toggled.connect(self._validate)
        self.phrase_input.textChanged.connect(self._validate)
        self._phrase = phrase

    def _validate(self) -> None:
        ok = self.ack.isChecked() and self.phrase_input.text().strip() == self._phrase
        self.confirm_btn.setEnabled(ok)

    def accept(self) -> None:
        if not self.confirm_btn.isEnabled():
            return
        self.approved_flash = True
        self.skip_backup = bool(self.skip_box and self.skip_box.isChecked())
        self.reboot = bool(self.reboot_box and self.reboot_box.isChecked())
        super().accept()


class RollbackConfirmDialog(BaseDialog):
    def __init__(self, plan: dict[str, Any], parent: QWidget | None = None,
                 *, allow_different_card: bool = False):
        super().__init__(parent, "回滚存储卡确认", width=650)
        actions = plan["actions"]
        self.body.addWidget(label(f"目标：{plan['target_display']}", "valueLabel", wrap=True))
        self.body.addWidget(label(
            f"备份 {plan['backup_id']} · 创建于 {plan['created_at'][:19].replace('T', ' ')}",
            "dialogBody", wrap=True,
        ))
        if actions:
            summary = f"将恢复或移除 {len(actions)} 个由本工具管理的文件，回到该次写入前的状态。"
        else:
            summary = "这些文件已经处于该备份记录的原始状态，本次只会更新备份状态。"
        self.body.addWidget(label(summary, "dialogBody", wrap=True))
        self.body.addWidget(Banner(
            "info", "只撤销本工具管理的文件",
            "照片、视频、CONFIG.CFG、其他 LUT、快门音效等不会被改动。若某个受管理文件在安装后被再次修改，"
            "本应用会拒绝整体回滚并指出冲突文件，不会静默覆盖你的改动。",
        ))
        if actions:
            preview = QPlainTextEdit()
            preview.setReadOnly(True)
            preview.setMaximumHeight(145)
            preview.setLineWrapMode(QPlainTextEdit.LineWrapMode.NoWrap)
            preview.setPlainText("\n".join(
                f"{'恢复' if a['action'] == 'restore' else '移除新增'}  {a['path']}" for a in actions
            ))
            self.body.addWidget(preview)
        if allow_different_card:
            self.body.addWidget(Banner(
                "warning", "存储卡卷序列号不同",
                "当前卡与备份记录的卡不是同一张。你已明确允许跨卡回滚；请确认目标盘符没有选错。",
            ))
        self.ack = QCheckBox("我确认按上述清单回滚到当前存储卡")
        self.body.addWidget(self.ack)
        self.add_footer_stretch()
        self.add_cancel("取消")
        self.confirm_btn = self.add_confirm("确认回滚", object_name="warningButton")
        self.confirm_btn.setEnabled(False)
        self.ack.toggled.connect(self.confirm_btn.setEnabled)


class ScrollableContent(QWidget):
    """Utility for scrollable bodies in larger dialogs."""

    def __init__(self, parent: QWidget | None = None):
        super().__init__(parent)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        self.scroll = QScrollArea()
        self.scroll.setWidgetResizable(True)
        self.scroll.setFrameShape(QFrame.Shape.NoFrame)
        self.inner = QWidget()
        self.inner_layout = QVBoxLayout(self.inner)
        self.inner_layout.setContentsMargins(0, 0, 6, 0)
        self.scroll.setWidget(self.inner)
        layout.addWidget(self.scroll)
