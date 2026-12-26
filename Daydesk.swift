import SwiftUI

enum Action: Int32 { case load, add, toggle, remove, saveNote, count, item }

struct TaskRow {
    let title: String
    let done: Bool
}

@main
struct Daydesk: App {
    var body: some Scene {
        Window("Daydesk", id: "desk") {
            Dashboard()
        }
        .defaultSize(width: 820, height: 520)
        .windowStyle(.hiddenTitleBar)
    }
}

struct Dashboard: View {
    @State private var tasks: [TaskRow] = []
    @State private var draft = ""
    @State private var note = ""
    @State private var saved = ""
    @State private var error = ""
    @State private var ready = false
    @FocusState private var focused: Bool
    private let accent = Color(red: 0.12, green: 0.55, blue: 0.47)
    private var completed: Int { tasks.filter(\.done).count }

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
            guard let row = call(.item, index) else { return nil }
            return TaskRow(title: String(row.dropFirst()), done: row.first == "+")
        }
    }

    private func load() {
        guard !ready else { return }
        do {
            let dir = URL.applicationSupportDirectory.appending(path: "Daydesk")
            try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
            guard let text = call(.load, 0, dir.appending(path: "board.txt").path) else { return }
            saved = text
            note = text
            refresh()
            ready = true
            focused = true
        } catch { self.error = error.localizedDescription }
    }

    private func add() {
        guard !draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
              call(.add, 0, draft) != nil else { return }
        draft = ""
        refresh()
        focused = true
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack {
                Label("Daydesk", systemImage: "square.grid.2x2.fill")
                    .foregroundStyle(accent).font(.title2.bold())
                Spacer()
                Text(Date.now, format: .dateTime.month().day().weekday(.wide))
                    .foregroundStyle(.secondary)
            }
            HStack(spacing: 16) {
                VStack(alignment: .leading, spacing: 14) {
                    HStack {
                        Text("待办").font(.title3.bold())
                        Spacer()
                        Text("已完成  \(completed) / \(tasks.count)").foregroundStyle(.secondary)
                    }
                    ProgressView(value: Double(completed), total: Double(max(1, tasks.count)))
                    HStack {
                        TextField("添加待办，回车确认", text: $draft)
                            .textFieldStyle(.plain).focused($focused).onSubmit(add)
                        Button(action: add) { Image(systemName: "plus.circle.fill").font(.title2) }
                            .buttonStyle(.plain).foregroundStyle(accent).help("添加待办")
                    }.padding(10).background(.quaternary.opacity(0.55), in: RoundedRectangle(cornerRadius: 9))
                    ScrollView {
                        LazyVStack(spacing: 0) {
                            ForEach(tasks.indices, id: \.self) { i in
                                let task = tasks[i]
                                HStack {
                                    Button {
                                        if call(.toggle, i) != nil { refresh() }
                                    } label: {
                                        Image(systemName: task.done ? "checkmark.circle.fill" : "circle")
                                            .font(.title3).foregroundStyle(accent)
                                    }.help(task.done ? "恢复待办" : "标记完成")
                                    Text(task.title).strikethrough(task.done)
                                        .foregroundStyle(task.done ? .secondary : .primary)
                                        .textSelection(.enabled)
                                    Spacer()
                                    Button {
                                        if call(.remove, i) != nil { refresh() }
                                    } label: { Image(systemName: "trash").foregroundStyle(.secondary) }
                                    .help("删除待办")
                                }.buttonStyle(.plain).padding(.vertical, 11)
                                Divider()
                            }
                        }
                    }.overlay {
                        if tasks.isEmpty { Label("暂无待办", systemImage: "checkmark.circle").foregroundStyle(.secondary) }
                    }
                }.padding(20).frame(maxWidth: .infinity, maxHeight: .infinity)
                    .background(.background, in: RoundedRectangle(cornerRadius: 16))
                VStack(alignment: .leading, spacing: 14) {
                    Label("随手记", systemImage: "square.and.pencil").font(.title3.bold())
                    TextEditor(text: $note).font(.body).scrollContentBackground(.hidden)
                        .overlay(alignment: .topLeading) {
                            if note.isEmpty { Text("记录想法、链接或备忘…").foregroundStyle(.secondary).padding(5).allowsHitTesting(false) }
                        }
                        .onChange(of: note) {
                            if note != saved, call(.saveNote, 0, note) != nil { saved = note }
                        }
                    Label(note == saved && ready ? "已保存到本机" : "未保存", systemImage: "internaldrive")
                        .font(.caption).foregroundStyle(.secondary)
                }.padding(20).frame(minWidth: 220, idealWidth: 280, maxWidth: 340)
                    .background(Color.orange.opacity(0.09), in: RoundedRectangle(cornerRadius: 16))
            }.disabled(!ready)
        }.padding(24).frame(minWidth: 660, minHeight: 380)
            .tint(accent).onAppear(perform: load)
            .alert("Daydesk", isPresented: Binding(get: { !error.isEmpty }, set: { if !$0 { error = "" } })) {
                Button("知道了") {}
            } message: { Text(error) }
    }
}
