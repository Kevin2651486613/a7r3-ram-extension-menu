import SwiftUI

struct PrimaryButtonStyle: ButtonStyle {
    var compact = false

    func makeBody(configuration: Configuration) -> some View {
        PrimaryButtonBody(configuration: configuration, compact: compact)
    }

    struct PrimaryButtonBody: View {
        let configuration: PrimaryButtonStyle.Configuration
        let compact: Bool
        @Environment(\.isEnabled) private var enabled
        @State private var hovering = false

        var body: some View {
            let shape = RoundedRectangle(cornerRadius: 8, style: .continuous)
            configuration.label
                .font(.system(size: compact ? 13 : 13.5, weight: .semibold))
                .foregroundStyle(Theme.onAccent)
                .padding(.horizontal, compact ? 16 : 20)
                .frame(height: compact ? 32 : 36)
                .background(shape.fill(hovering && enabled ? Theme.accentHover : Theme.accent))
                .opacity(enabled ? (configuration.isPressed ? 0.82 : 1) : 0.32)
                .animation(.easeOut(duration: 0.12), value: hovering)
                .onHover { hovering = $0 }
        }
    }
}

struct SecondaryButtonStyle: ButtonStyle {
    var compact = false

    func makeBody(configuration: Configuration) -> some View {
        SecondaryButtonBody(configuration: configuration, compact: compact)
    }

    struct SecondaryButtonBody: View {
        let configuration: SecondaryButtonStyle.Configuration
        let compact: Bool
        @Environment(\.isEnabled) private var enabled
        @State private var hovering = false

        var body: some View {
            let shape = RoundedRectangle(cornerRadius: 8, style: .continuous)
            configuration.label
                .font(.system(size: compact ? 13 : 13.5, weight: .medium))
                .foregroundStyle(Theme.ink)
                .padding(.horizontal, compact ? 14 : 17)
                .frame(height: compact ? 32 : 36)
                .background(shape.fill(hovering && enabled ? Theme.tint : Color.clear))
                .overlay(shape.stroke(Theme.lineStrong, lineWidth: 1))
                .opacity(enabled ? (configuration.isPressed ? 0.72 : 1) : 0.4)
                .animation(.easeOut(duration: 0.12), value: hovering)
                .onHover { hovering = $0 }
        }
    }
}

struct TextButtonStyle: ButtonStyle {
    var tint: Color = Theme.inkSecondary
    var size: CGFloat = 12.5

    func makeBody(configuration: Configuration) -> some View {
        TextButtonBody(configuration: configuration, tint: tint, size: size)
    }

    struct TextButtonBody: View {
        let configuration: TextButtonStyle.Configuration
        let tint: Color
        let size: CGFloat
        @Environment(\.isEnabled) private var enabled
        @State private var hovering = false

        var body: some View {
            configuration.label
                .font(.system(size: size, weight: .medium))
                .foregroundStyle(hovering && enabled ? Theme.ink : tint)
                .padding(.horizontal, 8)
                .frame(height: 26)
                .background(
                    RoundedRectangle(cornerRadius: 6, style: .continuous)
                        .fill(Theme.ink.opacity(hovering && enabled ? 0.06 : 0)))
                .opacity(enabled ? (configuration.isPressed ? 0.65 : 1) : 0.4)
                .animation(.easeOut(duration: 0.12), value: hovering)
                .onHover { hovering = $0 }
        }
    }
}

struct IconButton: View {
    let systemName: String
    let help: String
    var tint: Color = Theme.inkSecondary
    let action: () -> Void
    @State private var hovering = false

    var body: some View {
        Button(action: action) {
            Image(systemName: systemName)
                .font(.system(size: 12.5, weight: .medium))
                .foregroundStyle(hovering ? Theme.ink : tint)
                .frame(width: 28, height: 28)
                .background(
                    RoundedRectangle(cornerRadius: 6, style: .continuous)
                        .fill(Theme.ink.opacity(hovering ? 0.06 : 0)))
        }
        .buttonStyle(.plain)
        .onHover { hovering = $0 }
        .help(help)
    }
}

/// 印章式字标：一枚朱砂方印，里面是“拓”。
struct SealMark: View {
    var glyph = "拓"
    var size: CGFloat = 30

    var body: some View {
        Text(glyph)
            .font(.songti(size * 0.56, black: true))
            .foregroundStyle(Theme.sealInk)
            .frame(width: size, height: size)
            .background(
                RoundedRectangle(cornerRadius: size * 0.17, style: .continuous)
                    .fill(Theme.accent))
    }
}

struct ProgressRail: View {
    let progress: Double

    var body: some View {
        GeometryReader { geo in
            let clamped = min(max(progress, 0), 1)
            ZStack(alignment: .leading) {
                Rectangle().fill(Theme.hairline)
                Rectangle()
                    .fill(Theme.accent)
                    .frame(width: geo.size.width * clamped)
            }
        }
        .frame(height: 3)
        .animation(.easeOut(duration: 0.25), value: progress)
    }
}

/// 面板通用的“一张纸”：圆角、细线、没有渐变和玻璃。
struct SheetBackground: ViewModifier {
    var stroke: Color = Theme.hairline

    func body(content: Content) -> some View {
        content
            .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Theme.sheet))
            .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).stroke(stroke, lineWidth: 1))
            .shadow(color: Color.black.opacity(0.025), radius: 2, y: 1)
    }
}

extension View {
    func sheet(stroke: Color = Theme.hairline) -> some View {
        modifier(SheetBackground(stroke: stroke))
    }
}
