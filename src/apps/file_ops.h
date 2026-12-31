// Copying, moving, deleting and renaming. Windows does all of it, with its own
// questions and progress, in a thread of its own. Here is only what to undo.
#pragma once
#include "file_model.h"

#include <ole2.h>
#include <shobjidl.h>

#include <functional>
#include <thread>

struct FileJob {
    enum Kind { Copy, Move, Recycle, Erase, Rename, NewFolder, Restore } kind = Copy;
    struct Item {
        std::wstring path;         // What to work on.
        std::wstring folder;       // Where it goes.
        std::wstring name;         // New name, may be empty.
        std::vector<BYTE> id;      // Of something in the recycle bin.
    };
    std::vector<Item> items;
    bool undoing = false;
};

struct FileResult {
    FileJob job;
    HRESULT hr = S_OK;
    bool aborted = false;
    std::vector<std::wstring> created;  // What's there now.
    FileJob undo;                       // Nothing in it if it can't be undone.
};

namespace ops {

inline ComPtr<IShellItem> ItemOf(const std::wstring& path) {
    ComPtr<IShellItem> item;
    SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
    return item;
}

inline std::wstring PathOf(IShellItem* item) {
    PWSTR text = nullptr;
    std::wstring path;
    if (item && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &text)) && text) {
        path = text;
        CoTaskMemFree(text);
    }
    return path;
}

inline std::vector<BYTE> IdOf(IShellItem* item) {
    PIDLIST_ABSOLUTE id = nullptr;
    std::vector<BYTE> bytes;
    if (item && SUCCEEDED(SHGetIDListFromObject(item, &id)) && id) {
        bytes.assign((BYTE*)id, (BYTE*)id + ILGetSize(id));
        ILFree(id);
    }
    return bytes;
}

inline bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

inline bool SamePath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}
// Also true if they're the same.
inline bool IsInside(const std::wstring& path, const std::wstring& folder) {
    const std::wstring f = folder.ends_with(L'\\') ? folder : folder + L"\\", p = path + L"\\";
    return p.size() >= f.size() && SamePath(p.substr(0, f.size()), f);
}

// Works out what would undo a job. Only touches what the job itself made:
// if something was there before, it may hold files from before.
inline std::wstring Long(const std::wstring& path) {
    WCHAR full[1024];
    const DWORD size = path.find(L'~') == path.npos ? 0 : GetLongPathNameW(path.c_str(), full, ARRAYSIZE(full));
    return size && size < ARRAYSIZE(full) ? full : path;
}

class UndoNotes {
   public:
    explicit UndoNotes(const FileJob& job) : m_job(job) {
        m_undo.undoing = true;
        for (auto& item : m_job.items) {
            // Windows tells what it did with whole names, never with C:\USERS\JANUS~1.
            item.path = Long(item.path);
            item.folder = Long(item.folder);
        }
        for (auto& item : m_job.items) {
            const std::wstring target = TargetOf(item);
            m_existed.push_back(!target.empty() && !SamePath(target, item.path) && Exists(target));
        }
    }
    static std::wstring TargetOf(const FileJob::Item& item) {
        if (item.folder.empty()) {
            return L"";
        }
        return files::Join(item.folder, item.name.empty() ? files::NameOf(item.path) : item.name);
    }

    void Done(std::wstring from, std::wstring to, std::vector<BYTE> id) {
        // What has been moved away has its folder's name only.
        from = files::Join(Long(files::ParentOf(from)), files::NameOf(from));
        to = Long(to);
        int index = -1;
        for (int i = 0; i < (int)m_job.items.size(); i++) {
            if (SamePath(m_job.items[i].path, from) || (m_job.kind == FileJob::NewFolder && i == 0)) {
                index = i;
            }
        }
        if (index < 0) {
            return;  // Something inside of a folder. The folder counts.
        }
        const FileJob::Item& item = m_job.items[index];
        const bool ours = !m_existed[index] || !SamePath(TargetOf(item), to);
        FileJob::Item back;
        switch (m_job.kind) {
            case FileJob::Copy:
            case FileJob::NewFolder:
                m_undo.kind = FileJob::Recycle;
                back.path = to;
                break;
            case FileJob::Move:
            case FileJob::Rename:
                m_undo.kind = FileJob::Move;
                back.path = to;
                back.folder = files::ParentOf(item.path);
                back.name = files::NameOf(item.path);
                break;
            case FileJob::Recycle:
                m_undo.kind = FileJob::Restore;
                back.path = item.path;
                back.folder = files::ParentOf(item.path);
                back.name = files::NameOf(item.path);
                back.id = std::move(id);
                if (back.id.empty()) {
                    return;
                }
                break;
            case FileJob::Erase:
            case FileJob::Restore:
                return;
        }
        if (ours && !back.path.empty()) {
            m_undo.items.push_back(std::move(back));
        }
    }
    FileJob Undo() const { return m_undo; }

   private:
    FileJob m_job;
    FileJob m_undo;
    std::vector<char> m_existed;
};

// Hears from Windows what became of each file.
class Sink : public IFileOperationProgressSink {
   public:
    Sink(FileResult& result, UndoNotes& notes) : m_result(result), m_notes(notes) {}
    virtual ~Sink() = default;

    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (id == IID_IUnknown || id == __uuidof(IFileOperationProgressSink)) {
            *out = static_cast<IFileOperationProgressSink*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++m_count; }
    STDMETHODIMP_(ULONG) Release() override {
        const ULONG left = --m_count;
        if (!left) {
            delete this;
        }
        return left;
    }

    STDMETHODIMP StartOperations() override { return S_OK; }
    STDMETHODIMP FinishOperations(HRESULT) override { return S_OK; }
    STDMETHODIMP PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostRenameItem(DWORD, IShellItem* item, LPCWSTR, HRESULT hr, IShellItem* now) override {
        // The item may already have the new name, so the job knows better.
        (void)item;
        return m_result.job.items.empty() ? S_OK : Note(m_result.job.items[0].path, hr, now);
    }
    STDMETHODIMP PreMoveItem(DWORD, IShellItem* item, IShellItem*, LPCWSTR) override { return Before(item); }
    STDMETHODIMP PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT hr, IShellItem* now) override { return After(hr, now); }
    STDMETHODIMP PreCopyItem(DWORD, IShellItem* item, IShellItem*, LPCWSTR) override { return Before(item); }
    STDMETHODIMP PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT hr, IShellItem* now) override { return After(hr, now); }
    STDMETHODIMP PreDeleteItem(DWORD, IShellItem* item) override { return Before(item); }
    STDMETHODIMP PostDeleteItem(DWORD, IShellItem*, HRESULT hr, IShellItem* now) override {
        const std::wstring from = Take();
        // Without `now` it's gone for good.
        if (SUCCEEDED(hr) && now) {
            m_notes.Done(from, L"", IdOf(now));
        }
        return S_OK;
    }
    STDMETHODIMP PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    STDMETHODIMP PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT hr, IShellItem* now) override {
        return Note(L"", hr, now);
    }
    STDMETHODIMP UpdateProgress(UINT, UINT) override { return S_OK; }
    STDMETHODIMP ResetTimer() override { return S_OK; }
    STDMETHODIMP PauseTimer() override { return S_OK; }
    STDMETHODIMP ResumeTimer() override { return S_OK; }

   private:
    // Folders come around what's in them, so this is a stack.
    HRESULT Before(IShellItem* item) {
        m_open.push_back(PathOf(item));
        return S_OK;
    }
    std::wstring Take() {
        if (m_open.empty()) {
            return L"";
        }
        std::wstring from = std::move(m_open.back());
        m_open.pop_back();
        return from;
    }
    HRESULT After(HRESULT hr, IShellItem* now) { return Note(Take(), hr, now); }
    HRESULT Note(const std::wstring& from, HRESULT hr, IShellItem* now) {
        const std::wstring to = PathOf(now);
        if (SUCCEEDED(hr) && !to.empty()) {
            if (m_open.empty()) {
                m_result.created.push_back(to);
            }
            m_notes.Done(from, to, {});
        }
        return S_OK;
    }

    std::atomic<ULONG> m_count{1};
    FileResult& m_result;
    UndoNotes& m_notes;
    std::vector<std::wstring> m_open;
};

// Runs a command of an item's menu, by its name.
inline HRESULT Invoke(IShellItem* item, PCSTR verb, HWND owner) {
    ComPtr<IContextMenu> menu;
    HRESULT hr = item->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&menu));
    if (FAILED(hr)) {
        return hr;
    }
    HMENU handle = CreatePopupMenu();
    hr = menu->QueryContextMenu(handle, 0, 1, 0x7FFF, CMF_NORMAL);
    if (SUCCEEDED(hr)) {
        CMINVOKECOMMANDINFO info{};
        info.cbSize = sizeof(info);
        info.hwnd = owner;
        info.lpVerb = verb;
        info.nShow = SW_SHOWNORMAL;
        hr = menu->InvokeCommand(&info);
    }
    DestroyMenu(handle);
    return hr;
}

// The old way, for a Windows whose newer one doesn't work.
inline HRESULT RunOld(const FileJob& job, HWND owner, FileResult& result, UndoNotes& notes) {
    for (auto& item : job.items) {
        if (job.kind == FileJob::NewFolder) {
            if (!CreateDirectoryW(UndoNotes::TargetOf(item).c_str(), nullptr)) {
                return HRESULT_FROM_WIN32(GetLastError());
            }
        } else {
            std::wstring from = item.path, to;
            from.push_back(0);
            const bool same = job.kind == FileJob::Copy && SamePath(files::ParentOf(item.path), item.folder);
            to = same ? files::Join(item.folder, files::FreeName(item.folder, files::NameOf(item.path))) : UndoNotes::TargetOf(item);
            const std::wstring target = to;
            to.push_back(0);
            SHFILEOPSTRUCTW op{};
            op.hwnd = owner;
            op.pFrom = from.c_str();
            op.pTo = to.c_str();
            op.wFunc = job.kind == FileJob::Copy ? FO_COPY : job.kind == FileJob::Recycle || job.kind == FileJob::Erase ? FO_DELETE : FO_MOVE;
            op.fFlags = job.kind == FileJob::Erase ? 0 : FOF_ALLOWUNDO | FOF_WANTNUKEWARNING;
            if (job.undoing) {
                op.fFlags |= FOF_NOCONFIRMATION;
            }
            const int error = SHFileOperationW(&op);
            if (error || op.fAnyOperationsAborted) {
                result.aborted = op.fAnyOperationsAborted || error == 1223;
                return error ? E_FAIL : S_OK;
            }
            if (op.wFunc != FO_DELETE) {
                result.created.push_back(target);
                notes.Done(item.path, target, {});
            }
            continue;
        }
        result.created.push_back(UndoNotes::TargetOf(item));
        notes.Done(L"", UndoNotes::TargetOf(item), {});
    }
    return S_OK;
}

inline HRESULT RunNew(const FileJob& job, HWND owner, FileResult& result, UndoNotes& notes) {
    ComPtr<IFileOperation> op;
    HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&op));
    if (FAILED(hr)) {
        return hr;
    }
    DWORD flags = FOF_ALLOWUNDO | FOF_NOCONFIRMMKDIR | FOF_WANTNUKEWARNING;
    if (job.kind == FileJob::Recycle) {
        flags |= FOFX_RECYCLEONDELETE;
        if (job.undoing) {
            flags |= FOF_NOCONFIRMATION;  // It still asks before deleting for good.
        }
    } else if (job.kind == FileJob::Erase) {
        flags = 0;  // Windows asks first.
    } else if (job.kind == FileJob::Copy &&
               std::all_of(job.items.begin(), job.items.end(), [](auto& i) { return SamePath(files::ParentOf(i.path), i.folder); })) {
        flags |= FOF_RENAMEONCOLLISION;  // A copy next to the original.
    }
    hr = op->SetOperationFlags(flags);
    if (FAILED(hr)) {
        return hr;
    }
    op->SetOwnerWindow(owner);
    ComPtr<Sink> sink;
    sink.Attach(new Sink(result, notes));
    DWORD cookie = 0;
    hr = op->Advise(sink.Get(), &cookie);
    if (FAILED(hr)) {
        return hr;
    }
    int added = 0;
    HRESULT missing = S_OK;  // One that's gone doesn't keep the others from it.
    for (auto& item : job.items) {
        ComPtr<IShellItem> what, where;
        if (job.kind != FileJob::NewFolder) {
            if (!item.id.empty()) {
                hr = SHCreateItemFromIDList((PCIDLIST_ABSOLUTE)item.id.data(), IID_PPV_ARGS(&what));
            } else {
                hr = SHCreateItemFromParsingName(item.path.c_str(), nullptr, IID_PPV_ARGS(&what));
            }
            if (FAILED(hr)) {
                missing = std::exchange(hr, S_OK);
                continue;  // It's gone by now.
            }
        }
        if (!item.folder.empty() && FAILED(hr = SHCreateItemFromParsingName(item.folder.c_str(), nullptr, IID_PPV_ARGS(&where)))) {
            missing = std::exchange(hr, S_OK);
            continue;
        }
        const PCWSTR name = item.name.empty() ? nullptr : item.name.c_str();
        switch (job.kind) {
            case FileJob::Copy:
                hr = op->CopyItem(what.Get(), where.Get(), name, nullptr);
                break;
            case FileJob::Move:
                // In one folder, it's a new name.
                hr = name && SamePath(files::ParentOf(item.path), item.folder) ? op->RenameItem(what.Get(), name, nullptr)
                                                                              : op->MoveItem(what.Get(), where.Get(), name, nullptr);
                break;
            case FileJob::Restore:
                hr = op->MoveItem(what.Get(), where.Get(), name, nullptr);
                break;
            case FileJob::Recycle:
            case FileJob::Erase:
                hr = op->DeleteItem(what.Get(), nullptr);
                break;
            case FileJob::Rename:
                hr = op->RenameItem(what.Get(), item.name.c_str(), nullptr);
                break;
            case FileJob::NewFolder:
                hr = op->NewItem(where.Get(), FILE_ATTRIBUTE_DIRECTORY, name, nullptr, nullptr);
                break;
        }
        if (FAILED(hr)) {
            break;
        }
        added++;
    }
    if (added && SUCCEEDED(hr)) {
        hr = op->PerformOperations();
        BOOL aborted = FALSE;
        op->GetAnyOperationsAborted(&aborted);
        result.aborted = aborted;
    } else if (!added && SUCCEEDED(hr)) {
        hr = missing;
    }
    op->Unadvise(cookie);
    return hr;
}

// In a thread that has COM.
inline void RunHere(FileResult& result, HWND owner) {
    const FileJob& job = result.job;
    UndoNotes notes(job);
    FileJob left = job;
    if (job.kind == FileJob::Restore) {
        // What the recycle bin itself does. The rest is moved out of it.
        std::erase_if(left.items, [&](const FileJob::Item& item) {
            ComPtr<IShellItem> what;
            if (Exists(item.path) || item.id.empty() ||
                FAILED(SHCreateItemFromIDList((PCIDLIST_ABSOLUTE)item.id.data(), IID_PPV_ARGS(&what)))) {
                return false;
            }
            Invoke(what.Get(), "undelete", owner);
            for (int i = 0; i < 20 && !Exists(item.path); i++) {
                Sleep(25);
            }
            const bool back = Exists(item.path);
            if (back) {
                result.created.push_back(item.path);
            }
            return back;
        });
        if (left.items.empty()) {
            return;
        }
    }
    result.hr = RunNew(left, owner, result, notes);
    if (result.hr == E_NOTIMPL && job.kind != FileJob::Restore) {
        result.hr = RunOld(job, owner, result, notes);
    }
    result.undo = notes.Undo();
}

// `message` arrives at `window` with a FileResult* in lParam, to be deleted.
inline void Start(FileJob job, HWND window, UINT message) {
    std::thread([job = std::move(job), window, message]() mutable {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        auto result = std::make_unique<FileResult>();
        result->job = std::move(job);
        RunHere(*result, window);
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        if (PostMessageW(window, message, 0, (LPARAM)result.get())) {
            result.release();
        }
    }).detach();
}

// ---- Clipboard and dragging ----

inline ComPtr<IShellItemArray> ArrayOf(const std::vector<std::wstring>& paths) {
    std::vector<PIDLIST_ABSOLUTE> ids;
    for (auto& path : paths) {
        PIDLIST_ABSOLUTE id = nullptr;
        if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &id, 0, nullptr)) && id) {
            ids.push_back(id);
        }
    }
    ComPtr<IShellItemArray> array;
    if (!ids.empty()) {
        SHCreateShellItemArrayFromIDLists((UINT)ids.size(), (PCIDLIST_ABSOLUTE_ARRAY)ids.data(), &array);
    }
    for (auto id : ids) {
        ILFree(id);
    }
    return array;
}

inline ComPtr<IDataObject> DataOf(const std::vector<std::wstring>& paths) {
    ComPtr<IDataObject> data;
    if (auto array = ArrayOf(paths)) {
        array->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data));
    }
    return data;
}

inline FORMATETC EffectFormat() {
    static const CLIPFORMAT format = (CLIPFORMAT)RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
    return {format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
}

// Just the paths, which every program understands.
inline bool PathsToClipboard(const std::vector<std::wstring>& paths, bool cut) {
    std::wstring list;
    for (auto& path : paths) {
        list += path;
        list += L'\0';
    }
    list += L'\0';
    const size_t bytes = sizeof(DROPFILES) + list.size() * sizeof(wchar_t);
    HGLOBAL files = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes), effect = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    if (!files || !effect || !OpenClipboardSoon(nullptr)) {
        GlobalFree(files);
        GlobalFree(effect);
        return false;
    }
    auto* drop = (DROPFILES*)GlobalLock(files);
    drop->pFiles = sizeof(DROPFILES);
    drop->fWide = TRUE;
    memcpy(drop + 1, list.data(), list.size() * sizeof(wchar_t));
    GlobalUnlock(files);
    *(DWORD*)GlobalLock(effect) = cut ? DROPEFFECT_MOVE : DROPEFFECT_COPY;
    GlobalUnlock(effect);
    EmptyClipboard();
    const bool done = SetClipboardData(CF_HDROP, files) != nullptr;
    if (!done) {
        GlobalFree(files);
    }
    if (!SetClipboardData(EffectFormat().cfFormat, effect)) {
        GlobalFree(effect);
    }
    CloseClipboard();
    return done;
}

inline bool ToClipboard(const std::vector<std::wstring>& paths, bool cut) {
    if (paths.empty()) {
        return false;
    }
    ComPtr<IDataObject> data = DataOf(paths);
    if (!data) {
        return PathsToClipboard(paths, cut);
    }
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD))) {
        *(DWORD*)GlobalLock(memory) = cut ? DROPEFFECT_MOVE : DROPEFFECT_COPY | DROPEFFECT_LINK;
        GlobalUnlock(memory);
        FORMATETC format = EffectFormat();
        STGMEDIUM medium{};
        medium.tymed = TYMED_HGLOBAL;
        medium.hGlobal = memory;
        if (FAILED(data->SetData(&format, &medium, TRUE))) {
            GlobalFree(memory);
        }
    }
    if (FAILED(OleSetClipboard(data.Get()))) {
        return PathsToClipboard(paths, cut);
    }
    OleFlushClipboard();  // Stays when the window is closed.
    return true;
}

inline DWORD EffectOf(IDataObject* data) {
    FORMATETC format = EffectFormat();
    STGMEDIUM medium{};
    DWORD effect = DROPEFFECT_COPY;
    if (SUCCEEDED(data->GetData(&format, &medium))) {
        if (auto* p = (const DWORD*)GlobalLock(medium.hGlobal)) {
            effect = *p;
            GlobalUnlock(medium.hGlobal);
        }
        ReleaseStgMedium(&medium);
    }
    return effect;
}

// Files with a real path. Empty for what's in a phone or an archive.
inline std::vector<std::wstring> PathsIn(IDataObject* data) {
    std::vector<std::wstring> paths;
    FORMATETC format{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if (data && SUCCEEDED(data->GetData(&format, &medium))) {
        HDROP drop = (HDROP)medium.hGlobal;
        const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n; i++) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
            DragQueryFileW(drop, i, path.data(), (UINT)path.size());
            path.pop_back();
            paths.push_back(path);
        }
        ReleaseStgMedium(&medium);
    }
    return paths;
}

// Lets the folder itself take something, whatever it is.
inline bool HandOver(IDataObject* data, const std::wstring& folder, DWORD keys, DWORD effect) {
    ComPtr<IDropTarget> target;
    ComPtr<IShellItem> item = ItemOf(folder);
    if (!item || FAILED(item->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&target)))) {
        return false;
    }
    DWORD allowed = effect;
    POINTL at{};
    if (FAILED(target->DragEnter(data, keys, at, &allowed)) || allowed == DROPEFFECT_NONE) {
        target->DragLeave();
        return false;
    }
    allowed = effect;
    return SUCCEEDED(target->Drop(data, keys, at, &allowed));
}

// Moving on one drive, copying to another, like Windows does.
inline DWORD DefaultEffect(const std::vector<std::wstring>& from, const std::wstring& to, DWORD keys, DWORD allowed) {
    DWORD effect;
    if ((keys & MK_CONTROL) && !(keys & MK_SHIFT)) {
        effect = DROPEFFECT_COPY;
    } else if (keys & MK_SHIFT) {
        effect = DROPEFFECT_MOVE;
    } else {
        effect = !from.empty() && PathIsSameRootW(from[0].c_str(), to.c_str()) ? DROPEFFECT_MOVE : DROPEFFECT_COPY;
    }
    return allowed & effect ? effect : allowed & DROPEFFECT_COPY ? DROPEFFECT_COPY : allowed & DROPEFFECT_MOVE;
}

// The full menu of Windows, with everything other programs have added.
class SystemMenu {
   public:
    // Forwards messages while the menu is open.
    static bool Message(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) {
        SystemMenu* now = Current();
        if (!now || (message != WM_INITMENUPOPUP && message != WM_DRAWITEM && message != WM_MEASUREITEM && message != WM_MENUCHAR)) {
            return false;
        }
        result = 0;
        if (now->m_third) {
            return SUCCEEDED(now->m_third->HandleMenuMsg2(message, wParam, lParam, &result));
        }
        return now->m_second && SUCCEEDED(now->m_second->HandleMenuMsg(message, wParam, lParam));
    }

    // Returns the name of the command if it's one that we should do.
    std::string Show(HWND window, const std::vector<std::wstring>& paths, const std::wstring& folder, POINT at) {
        ComPtr<IContextMenu> menu;
        if (paths.empty()) {
            // Of the folder's background.
            ComPtr<IShellItem> item = ItemOf(folder);
            ComPtr<IShellFolder> shell;
            if (item && SUCCEEDED(item->BindToHandler(nullptr, BHID_SFObject, IID_PPV_ARGS(&shell)))) {
                shell->CreateViewObject(window, IID_PPV_ARGS(&menu));
            }
        } else if (auto array = ArrayOf(paths)) {
            array->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&menu));
        }
        if (!menu) {
            return "";
        }
        HMENU handle = CreatePopupMenu();
        const UINT extended = GetKeyState(VK_SHIFT) < 0 ? CMF_EXTENDEDVERBS : 0;
        std::string verb;
        if (SUCCEEDED(menu->QueryContextMenu(handle, 0, 1, 0x7FFF, CMF_EXPLORE | CMF_CANRENAME | extended))) {
            menu.As(&m_second);
            menu.As(&m_third);
            Current() = this;
            const UINT id = TrackPopupMenuEx(handle, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, window, nullptr);
            Current() = nullptr;
            if (id) {
                char name[128] = "";
                menu->GetCommandString(id - 1, GCS_VERBA, nullptr, name, ARRAYSIZE(name));
                verb = name;
                if (verb != "rename" && verb != "delete" && verb != "cut" && verb != "copy" && verb != "paste") {
                    CMINVOKECOMMANDINFOEX info{};
                    info.cbSize = sizeof(info);
                    info.fMask = CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE;
                    info.hwnd = window;
                    info.lpVerb = MAKEINTRESOURCEA(id - 1);
                    info.lpVerbW = MAKEINTRESOURCEW(id - 1);
                    info.lpDirectoryW = folder.c_str();
                    info.nShow = SW_SHOWNORMAL;
                    info.ptInvoke = at;
                    menu->InvokeCommand((CMINVOKECOMMANDINFO*)&info);
                    verb = "done";
                }
            }
        }
        DestroyMenu(handle);
        return verb;
    }

   private:
    static SystemMenu*& Current() {
        static thread_local SystemMenu* current = nullptr;
        return current;
    }
    ComPtr<IContextMenu2> m_second;
    ComPtr<IContextMenu3> m_third;
};

}  // namespace ops
