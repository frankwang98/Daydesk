import SwiftUI
import AppKit
import Combine

enum Action: Int32 {
    case load, add, toggle, remove, saveNote, count, item, today, view, focus, move, undo
    case dayShift, dayLabel, report, backup, restore, summary, noteGet, canUndo, todayLabel, title, edit, close
}

struct TaskRow {
    let title: String
    let done: Bool
    let focus: Bool
    let scope: Int
}


// Normal window close and Cmd-Q are separate AppKit lifecycle paths.
// Keep the SwiftUI window's existing delegate behavior via forwarding.
@MainActor
final class DaydeskAppDelegate: NSObject, NSApplicationDelegate {
    var canClose: (() -> Bool)?

    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        (canClose?() ?? true) ? .terminateNow : .terminateCancel
    }
}

final class CloseProbeView: NSView {
    var attached: ((NSWindow) -> Void)?
    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        if let window { attached?(window) }
    }
}

struct WindowCloseGuard: NSViewRepresentable {
    let canClose: () -> Bool

    final class Coordinator: NSObject, NSWindowDelegate {
        var canClose: () -> Bool
        weak var window: NSWindow?
        // Objective-C's delegate capability discovery and forwarding are
        // nonisolated NSObject overrides; access is on AppKit's main thread.
        nonisolated(unsafe) weak var previous: NSWindowDelegate?

        init(canClose: @escaping () -> Bool) { self.canClose = canClose }

        func install(on newWindow: NSWindow) {
            if window !== newWindow { uninstall() }
            window = newWindow
            if newWindow.delegate !== self {
                previous = newWindow.delegate
                newWindow.delegate = self
            }
        }

        func uninstall() {
            if let window, window.delegate === self { window.delegate = previous }
            window = nil
            previous = nil
        }

        func windowShouldClose(_ sender: NSWindow) -> Bool {
            guard canClose() else { return false }
            return previous?.windowShouldClose?(sender) ?? true
        }

        override nonisolated func responds(to selector: Selector!) -> Bool {
            super.responds(to: selector) || (previous?.responds(to: selector) ?? false)
        }

        override nonisolated func forwardingTarget(for selector: Selector!) -> Any? {
            if let previous, previous.responds(to: selector) { return previous }
            return super.forwardingTarget(for: selector)
        }
    }

    func makeCoordinator() -> Coordinator { Coordinator(canClose: canClose) }

    func makeNSView(context: Context) -> CloseProbeView {
        let view = CloseProbeView()
        let coordinator = context.coordinator
        view.attached = { [weak coordinator] window in coordinator?.install(on: window) }
        return view
    }

    func updateNSView(_ nsView: CloseProbeView, context: Context) {
        context.coordinator.canClose = canClose
        if let window = nsView.window { context.coordinator.install(on: window) }
    }

    static func dismantleNSView(_ nsView: CloseProbeView, coordinator: Coordinator) {
        coordinator.uninstall()
        nsView.attached = nil
    }
}

@main
struct Daydesk: App {
    @NSApplicationDelegateAdaptor(DaydeskAppDelegate.self) private var appDelegate
    var body: some Scene {
        Window("Daydesk", id: "desk") { Dashboard(appDelegate: appDelegate) }
            .defaultSize(width: 940, height: 610)
            .windowStyle(.hiddenTitleBar)
    }
}

struct Dashboard: View {
    let appDelegate: DaydeskAppDelegate
    @State private var tasks: [TaskRow] = []
    @State private var draft = ""
    @State private var note = ""
    @State private var saved = ""
    @State private var error = ""
    @State private var notice = "数据仅保存在本机"
    @State private var summary = ""
    @State private var day = ""
    @State private var today = ""
    @State private var selection = 0
    @State private var ready = false
    @State private var canUndo = false
    @State private var editIndex: Int? = nil
    @State private var editText = ""
    @State private var showEdit = false
    @State private var confirmRestore = false
    @FocusState private var focused: Bool
    private let accent = Color(red: 0.12, green: 0.55, blue: 0.47)
    private let labels = ["今天", "本周", "以后", "已完成"]
    private let ticker = Timer.publish(every: 60, on: .main, in: .common).autoconnect()

    private func localDay() -> String {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.calendar = Calendar(identifier: .gregorian)
        f.timeZone = .current
        f.dateFormat = "yyyy-MM-dd"
        return f.string(from: .now)
    }

    private func call(_ action: Action, _ index: Int = 0, _ value: String = "") -> String? {
        let reply = String(cString: desk(action.rawValue, index, value))
        guard reply.first == "=" else {
            error = String(reply.dropFirst())
            return nil
        }
        return String(reply.dropFirst())
    }

    private func refresh() {
        guard let count = Int(call(.count) ?? "") else { return }
        tasks = (0..<count).compactMap { index in
            guard let row = call(.item, index), row.count >= 3 else { return nil }
            let chars = Array(row.prefix(3))
            return TaskRow(title: String(row.dropFirst(3)), done: chars[0] == "+",
                           focus: chars[1] == "*", scope: Int(String(chars[2])) ?? 0)
        }
        summary = call(.summary) ?? ""
        canUndo = call(.canUndo) == "1"
        day = call(.dayLabel) ?? today
    }

    private func setNote(_ text: String) {
        saved = text
        note = text
    }

    @discardableResult private func saveNote() -> Bool {
        guard ready, note != saved else { return true }
        guard call(.saveNote, 0, note) != nil else { return false }
        saved = note
        notice = "已自动保存"
        return true
    }

    // Retrying at both close entry points prevents a failed automatic save
    // from silently losing the draft. Choosing "continue editing" cancels close.
    private func confirmClose() -> Bool {
        guard ready, note != saved else { return true }
        let reply = String(cString: desk(Action.saveNote.rawValue, 0, note))
        if reply.first == "=" {
            saved = note
            notice = "已自动保存"
            return true
        }
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = "工作记录尚未保存"
        alert.informativeText = String(reply.dropFirst()) + "\n继续编辑以重试保存，或明确放弃未保存的修改。"
        alert.addButton(withTitle: "继续编辑")
        alert.addButton(withTitle: "放弃并退出")
        return alert.runModal() == .alertSecondButtonReturn
    }

    private func load() {
        guard !ready else { return }
        do {
            let dir = URL.applicationSupportDirectory.appending(path: "Daydesk")
            try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
            guard call(.load, 0, dir.appending(path: "board.txt").path) != nil else { return }
            let date = localDay()
            guard let text = call(.today, 0, date) else { _ = call(.close); return }
            today = date
            selection = 0
            setNote(text)
            ready = true
            refresh()
            focused = true
        } catch { self.error = error.localizedDescription }
    }

    private func checkDate() {
        let date = localDay()
        guard ready, date != today, saveNote(), let text = call(.today, 0, date) else { return }
        today = date
        setNote(text)
        refresh()
    }

    private func add() {
        guard !draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
              call(.add, 0, draft) != nil else { return }
        if selection == 3 { selection = 0; _ = call(.view, 0) }
        draft = ""
        refresh()
        focused = true
    }

    private func change(_ action: Action, _ index: Int = 0, _ value: String = "") {
        if call(action, index, value) != nil { refresh() }
    }

    private func shift(_ index: Int) {
        guard saveNote(), let text = call(.dayShift, index) else { return }
        setNote(text)
        refresh()
    }

    private func copyReport() {
        guard saveNote(), let text = call(.report) else { return }
        NSPasteboard.general.clearContents()
        if NSPasteboard.general.setString(text, forType: .string) { notice = "已复制 Markdown 工作总结" }
        else { error = "无法写入剪贴板" }
    }

    private func startEdit(_ index: Int) {
        guard let text = call(.title, index) else { return }
        editIndex = index
        editText = text
        showEdit = true
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack(alignment: .center) {
                VStack(alignment: .leading, spacing: 4) {
                    Label("Daydesk", systemImage: "square.grid.2x2.fill")
                        .foregroundStyle(accent).font(.title2.bold())
                    Text("把今天做好。").foregroundStyle(.secondary).font(.caption)
                }
                Spacer()
                Text(today).font(.subheadline.monospacedDigit()).foregroundStyle(.secondary)
                Menu {
                    Button("创建本地备份") {
                        if saveNote(), let message = call(.backup) { notice = message }
                    }
                    Button("从手动备份恢复…") { confirmRestore = true }
                } label: { Label("数据", systemImage: "externaldrive") }
                    .menuStyle(.borderlessButton).fixedSize()
            }
            HStack(spacing: 10) {
                Image(systemName: "sparkles").foregroundStyle(accent)
                Text(summary).font(.subheadline.weight(.medium))
                Spacer()
                if canUndo {
                    Button("撤销删除", systemImage: "arrow.uturn.backward") { change(.undo) }
                        .buttonStyle(.borderless)
                }
            }.padding(12).background(accent.opacity(0.09), in: RoundedRectangle(cornerRadius: 10))

            HStack(alignment: .top, spacing: 16) {
                VStack(alignment: .leading, spacing: 12) {
                    Text("待办清单").font(.title3.bold())
                    Picker("任务分类", selection: $selection) {
                        ForEach(0..<4) { i in Text(labels[i]).tag(i) }
                    }.pickerStyle(.segmented).onChange(of: selection) { _, value in
                        change(.view, value)
                    }
                    HStack(spacing: 8) {
                        TextField(selection == 3 ? "添加新的今日任务" : "输入任务，回车添加", text: $draft)
                            .textFieldStyle(.plain).focused($focused).onSubmit(add)
                        Button(action: add) { Image(systemName: "plus.circle.fill").font(.title2) }
                            .buttonStyle(.plain).foregroundStyle(accent).help("添加待办")
                            .disabled(draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                    }.padding(10).background(.quaternary.opacity(0.5), in: RoundedRectangle(cornerRadius: 9))
                    ScrollView {
                        LazyVStack(spacing: 0) {
                            ForEach(tasks.indices, id: \.self) { i in
                                let task = tasks[i]
                                HStack(spacing: 9) {
                                    Button {
                                        change(.toggle, i)
                                    } label: {
                                        Image(systemName: task.done ? "checkmark.circle.fill" : "circle")
                                            .font(.title3).foregroundStyle(accent)
                                    }.buttonStyle(.plain).help(task.done ? "恢复待办" : "标记完成")
                                    if selection == 0 && !task.done {
                                        Button { change(.focus, i) } label: {
                                            Image(systemName: task.focus ? "star.fill" : "star")
                                                .foregroundStyle(task.focus ? Color.orange : .secondary)
                                        }.buttonStyle(.plain).help("设为今日重点，最多三项")
                                    }
                                    Text(task.title).strikethrough(task.done)
                                        .foregroundStyle(task.done ? .secondary : .primary)
                                        .textSelection(.enabled).fixedSize(horizontal: false, vertical: true)
                                    Spacer(minLength: 4)
                                    Menu {
                                        Button("编辑") { startEdit(i) }
                                        ForEach(0..<3) { scope in
                                            Button("移至" + labels[scope]) { change(.move, i, String(scope)) }
                                                .disabled(task.scope == scope)
                                        }
                                        Divider()
                                        Button("删除", role: .destructive) { change(.remove, i) }
                                    } label: { Image(systemName: "ellipsis.circle").font(.title3) }
                                        .menuStyle(.borderlessButton).fixedSize().help("任务操作")
                                }.padding(.vertical, 10)
                                Divider()
                            }
                        }
                    }.overlay {
                        if tasks.isEmpty {
                            VStack(spacing: 6) {
                                Image(systemName: "checkmark.circle").font(.title2)
                                Text(selection == 3 ? "暂无完成记录" : "这里很清爽")
                                if selection != 3 { Text("添加一项任务开始吧").font(.caption) }
                            }.foregroundStyle(.secondary)
                        }
                    }
                }.padding(18).frame(maxWidth: .infinity, maxHeight: .infinity)
                    .background(.background, in: RoundedRectangle(cornerRadius: 14))
                VStack(alignment: .leading, spacing: 12) {
                    Label("工作记录", systemImage: "square.and.pencil").font(.title3.bold())
                    HStack {
                        Button { shift(0) } label: { Image(systemName: "chevron.left") }.help("前一天")
                        Spacer()
                        Text(day).font(.subheadline.monospacedDigit())
                        Spacer()
                        Button("今天") { shift(1) }.disabled(day == today)
                        Button { shift(2) } label: { Image(systemName: "chevron.right") }
                            .disabled(day == today).help("后一天")
                    }.buttonStyle(.borderless)
                    TextEditor(text: $note).font(.body).scrollContentBackground(.hidden)
                        .overlay(alignment: .topLeading) {
                            if note.isEmpty {
                                Text("进展、问题、解决方法、下一步…")
                                    .foregroundStyle(.secondary).padding(5).allowsHitTesting(false)
                            }
                        }.onChange(of: note) { _, _ in _ = saveNote() }
                    Divider()
                    Button(action: copyReport) {
                        Label("复制工作总结 · Markdown", systemImage: "doc.on.doc")
                            .frame(maxWidth: .infinity)
                    }.buttonStyle(.borderedProminent)
                    HStack {
                        Label(note == saved ? notice : "未保存", systemImage: "internaldrive")
                            .font(.caption).foregroundStyle(note == saved ? Color.secondary : Color.red)
                        Spacer()
                        if note != saved { Button("重试保存") { _ = saveNote() }.buttonStyle(.borderless) }
                    }
                }.padding(18).frame(minWidth: 280, idealWidth: 350, maxWidth: 410, maxHeight: .infinity)
                    .background(accent.opacity(0.055), in: RoundedRectangle(cornerRadius: 14))
            }
        }.padding(22).frame(minWidth: 740, minHeight: 420)
            .disabled(!ready).tint(accent)
            .background(WindowCloseGuard(canClose: confirmClose))
            .onAppear {
                appDelegate.canClose = confirmClose
                load()
            }
            .onReceive(ticker) { _ in checkDate() }
            .onDisappear {
                // Normal close has already passed the guard (or loaded no data).
                if ready { _ = call(.close); ready = false }
                appDelegate.canClose = nil
            }
            .alert("Daydesk", isPresented: Binding(get: { !error.isEmpty }, set: { if !$0 { error = "" } })) {
                Button("知道了") {}
            } message: { Text(error) }
            .alert("恢复手动备份？", isPresented: $confirmRestore) {
                Button("取消", role: .cancel) {}
                Button("恢复", role: .destructive) {
                    if saveNote(), let text = call(.restore) {
                        setNote(text); refresh(); notice = "已恢复备份"
                    }
                }
            } message: { Text("当前数据会保存在上一次备份文件中，手动备份将成为当前工作台。") }
            .sheet(isPresented: $showEdit) {
                VStack(alignment: .leading, spacing: 14) {
                    Text("编辑任务").font(.headline)
                    TextField("任务名称", text: $editText)
                        .textFieldStyle(.roundedBorder)
                    HStack {
                        Spacer()
                        Button("取消", role: .cancel) { showEdit = false }
                        Button("保存") {
                            if let index = editIndex, call(.edit, index, editText) != nil {
                                showEdit = false; refresh()
                            }
                        }.keyboardShortcut(.defaultAction)
                            .disabled(editText.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                    }
                }.padding(24).frame(width: 380)
            }
    }
}
