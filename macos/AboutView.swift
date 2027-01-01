import SwiftUI

struct AboutView: View {
    let version: String
    let upstreamRepo: String
    let upstreamTag: String
    let upstreamCommit: String
    let onClose: () -> Void

    var body: some View {
        VStack(spacing: 0) {
            SealMark(size: 44)
                .padding(.top, 30)

            Text("A7R3 一键注入")
                .font(.songti(27, black: true))
                .foregroundStyle(Theme.ink)
                .padding(.top, 14)

            Text("版本 \(version)")
                .font(.monoLabel(11))
                .foregroundStyle(Theme.inkTertiary)
                .padding(.top, 4)

            Text("把第 7 大类「拓展菜单」，轻巧地放进相机内存。\n只编译你勾选的功能；关闭相机，原厂菜单即刻回归。\n纯 RAM 注入，不写入相机闪存。")
                .font(.system(size: 12.5))
                .foregroundStyle(Theme.inkSecondary)
                .multilineTextAlignment(.center)
                .lineSpacing(3)
                .fixedSize(horizontal: false, vertical: true)
                .padding(.top, 18)
                .padding(.horizontal, 24)

            Rectangle()
                .fill(Theme.hairline)
                .frame(height: 1)
                .padding(.horizontal, 30)
                .padding(.top, 20)

            HStack(spacing: 0) {
                Text("上游仓库：\(upstreamRepo)")
                Spacer()
                Text("GPLv3")
            }
            .font(.system(size: 11.5))
            .foregroundStyle(Theme.inkTertiary)
            .padding(.horizontal, 34)
            .padding(.top, 12)

            Text("配套上游版本：\(upstreamTag)（提交 \(upstreamCommit)）")
                .font(.system(size: 11.5, weight: .medium))
                .foregroundStyle(Theme.inkSecondary)
                .padding(.top, 4)

            Text("© 2026 A7R3 拓展菜单 contributors · macOS 适配：Hxxx")
                .font(.system(size: 11))
                .foregroundStyle(Theme.inkTertiary)
                .padding(.top, 4)

            Button("好") {
                onClose()
            }
            .buttonStyle(PrimaryButtonStyle(compact: true))
            .keyboardShortcut(.defaultAction)
            .padding(.top, 18)
            .padding(.bottom, 24)
        }
        .frame(width: 420, height: 440)
        .background(Theme.canvas)
    }
}
