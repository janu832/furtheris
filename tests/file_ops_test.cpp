#include "../src/apps/file_ops.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
static void Put(const std::wstring& path, const char* text) { WriteFileText(path, text, false); }
static FileResult Do(FileJob::Kind kind, std::vector<FileJob::Item> items) {
    FileResult r; r.job.kind = kind; r.job.items = std::move(items);
    std::printf("job %d\n", (int)kind); std::fflush(stdout);
    ops::RunHere(r, nullptr);
    if (FAILED(r.hr)) std::printf("job %d: 0x%08lX\n", (int)kind, (unsigned long)r.hr);
    return r;
}
static FileResult Undo(const FileResult& of) { FileResult r; r.job = of.undo; ops::RunHere(r, nullptr); return r; }
int wmain() {
    OleInitialize(nullptr);
    CHECK(ops::IsInside(L"C:\\a\\b", L"C:\\A") && ops::IsInside(L"C:\\a", L"C:\\a") && !ops::IsInside(L"C:\\ab", L"C:\\a") && ops::IsInside(L"C:\\a", L"C:\\"));
    CHECK(ops::DefaultEffect({L"C:\\a"}, L"C:\\b", 0, 7) == DROPEFFECT_MOVE && ops::DefaultEffect({L"C:\\a"}, L"D:\\b", 0, 7) == DROPEFFECT_COPY);
    CHECK(ops::DefaultEffect({L"C:\\a"}, L"C:\\b", MK_CONTROL, 7) == DROPEFFECT_COPY && ops::DefaultEffect({L"C:\\a"}, L"C:\\b", 0, DROPEFFECT_COPY) == DROPEFFECT_COPY);
    WCHAR temp[MAX_PATH]; GetTempPathW(MAX_PATH, temp);
    const std::wstring root = files::Join(ops::Long(temp), L"furtheris-ops-test"), a = root + L"\\a", b = root + L"\\b";
    auto clean = [&] {
        for (auto& folder : {a, b}) { std::vector<FileEntry> left; files::Read(folder, true, left); for (auto& e : left) e.folder ? RemoveDirectoryW(e.path.c_str()) : DeleteFileW(e.path.c_str()); }
        for (auto& f : {a, b, root}) RemoveDirectoryW(f.c_str());
    };
    clean();
    for (auto& f : {root, a, b}) CreateDirectoryW(f.c_str(), nullptr);
    Put(a + L"\\1.txt", "one"); Put(a + L"\\2.txt", "two"); Put(b + L"\\2.txt", "old");

    // What would undo a job never touches what was there before.
    { FileJob j; j.kind = FileJob::Move; j.items = {{a + L"\\1.txt", b, L"", {}}, {a + L"\\2.txt", b, L"", {}}};
      ops::UndoNotes n(j); n.Done(a + L"\\1.txt", b + L"\\1.txt", {}); n.Done(a + L"\\2.txt", b + L"\\2.txt", {}); n.Done(L"x", L"y", {});
      CHECK(n.Undo().kind == FileJob::Move && n.Undo().items.size() == 1 && n.Undo().items[0].folder == a && n.Undo().items[0].name == L"1.txt"); }

    auto r = Do(FileJob::Copy, {{a + L"\\1.txt", b, L"", {}}});
    CHECK(r.hr == S_OK && r.created.size() == 1 && ReadFileText(b + L"\\1.txt") == "one" && r.undo.items.size() == 1 && r.undo.kind == FileJob::Recycle);
    Undo(r); CHECK(!ops::Exists(b + L"\\1.txt") && ops::Exists(a + L"\\1.txt"));
    // The same through the short names, where the disk has them.
    WCHAR sa[MAX_PATH], sb[MAX_PATH];
    if (GetShortPathNameW(a.c_str(), sa, MAX_PATH) && GetShortPathNameW(b.c_str(), sb, MAX_PATH)) {
        std::printf("short: %ls\n", sa);
        r = Do(FileJob::Copy, {{sa + std::wstring(L"\\1.txt"), sb, L"", {}}});
        CHECK(r.created.size() == 1 && r.undo.items.size() == 1 && r.undo.kind == FileJob::Recycle);
        Undo(r); CHECK(!ops::Exists(b + L"\\1.txt") && ops::Exists(a + L"\\1.txt"));
    }
    r = Do(FileJob::Copy, {{a + L"\\1.txt", a, L"", {}}});
    CHECK(r.created.size() == 1 && !ops::SamePath(r.created[0], a + L"\\1.txt") && ReadFileText(r.created[0]) == "one");
    Undo(r); CHECK(!ops::Exists(r.created[0]) && ops::Exists(a + L"\\1.txt"));
    r = Do(FileJob::Move, {{a + L"\\1.txt", b, L"", {}}});
    CHECK(!ops::Exists(a + L"\\1.txt") && ReadFileText(b + L"\\1.txt") == "one");
    Undo(r); CHECK(ops::Exists(a + L"\\1.txt") && !ops::Exists(b + L"\\1.txt"));
    r = Do(FileJob::Rename, {{a + L"\\1.txt", a, L"jeden.txt", {}}});
    CHECK(ops::Exists(a + L"\\jeden.txt"));
    Undo(r); CHECK(ops::Exists(a + L"\\1.txt") && !ops::Exists(a + L"\\jeden.txt"));
    r = Do(FileJob::NewFolder, {{L"", b, L"Nowy folder", {}}});
    CHECK(GetFileAttributesW((b + L"\\Nowy folder").c_str()) & FILE_ATTRIBUTE_DIRECTORY);
    Undo(r); CHECK(!ops::Exists(b + L"\\Nowy folder"));
    CHECK(ReadFileText(b + L"\\2.txt") == "old");

    std::printf("to clipboard: %d\n", ops::ToClipboard({a + L"\\1.txt", a + L"\\2.txt"}, true));
    ComPtr<IDataObject> data;
    if (SUCCEEDED(OleGetClipboard(&data)) && data) { auto p = ops::PathsIn(data.Get()); std::printf("clipboard: %zu files, effect %lu\n", p.size(), ops::EffectOf(data.Get())); }
    data = nullptr;
    clean();
    std::puts("file jobs: ok");
}
