#include "../src/apps/file_model.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static void Put(const std::wstring& path, size_t size) { WriteFileText(path, std::string(size, 'x'), false); }

int wmain() {
    g_language = 1;
    CHECK(files::ParentOf(L"C:\\a\\b") == L"C:\\a" && files::ParentOf(L"C:\\a") == L"C:\\" && files::ParentOf(L"C:\\") == files::kHome);
    CHECK(files::ParentOf(files::kHome).empty() && files::ParentOf(L"\\\\pc\\share") == files::kHome);
    CHECK(files::ParentOf(L"\\\\pc\\share\\x") == L"\\\\pc\\share" && files::ParentOf(L"C:\\a\\") == L"C:\\");
    CHECK(files::Trail(L"C:\\a\\b").size() == 4 && files::Trail(L"C:\\a\\b")[1] == L"C:\\");
    CHECK(files::NameOf(L"C:\\a\\bc") == L"bc" && files::NameOf(L"C:\\") == L"C:\\");
    CHECK(files::FormatSize(0) == L"0 B" && files::FormatSize(999) == L"999 B" && files::FormatSize(1536) == L"1,50 KB");
    g_language = 2;
    CHECK(files::FormatSize(1536) == L"1.50 KB");
    g_language = 1;
    CHECK(files::FormatSize(15ull << 30) == L"15,0 GB" && files::FormatSize(1023ull << 20) == L"1,00 GB");
    CHECK(files::Count(1, L"element", L"elementy", L"elementów") == L"1 element");
    CHECK(files::Count(22, L"element", L"elementy", L"elementów") == L"22 elementy");
    CHECK(files::Count(12, L"element", L"elementy", L"elementów") == L"12 elementów");
    CHECK(files::Count(0, L"element", L"elementy", L"elementów") == L"0 elementów");
    CHECK(files::MatchesName(L"Zdjęcie z Łodzi.JPG", L"łodzi zdj") && !files::MatchesName(L"abc", L"abd"));
    CHECK(!files::ProblemWith(L"a:b").empty() && !files::ProblemWith(L" ").empty() && !files::ProblemWith(L"a.").empty());
    CHECK(files::ProblemWith(L"Umowa (2).docx").empty());
    CHECK(files::ForExplorer(L"C:\\a b", L"") == L"\"C:\\a b\"" && files::ForExplorer(L"C:\\", L"") == L"C:\\");
    CHECK(files::ForExplorer(L"C:\\a", L"C:\\a\\b.txt") == L"/select,\"C:\\a\\b.txt\"" && files::ForExplorer(L"C:\\", L"C:\\b") == L"/select,\"C:\\b\"");
    CHECK(files::ForExplorer(L"C:\\a", L"C:\\c\\b.txt") == L"\"C:\\a\"");  // Found by a search, or in another column.
    CHECK(files::ForExplorer(files::kHome, L"C:\\") == L"shell:MyComputerFolder" && files::ForExplorer(files::kBin, L"") == L"shell:RecycleBinFolder");
    CHECK(!files::Drives().empty());

    WCHAR temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring root = files::Join(temp, L"furtheris-files-test");
    for (PCWSTR folder : {L"", L"\\Zdjęcia", L"\\Zdjęcia\\2026", L"\\b"}) CreateDirectoryW((root + folder).c_str(), nullptr);
    Put(root + L"\\plik10.txt", 10); Put(root + L"\\plik2.txt", 200); Put(root + L"\\a.zip", 50);
    Put(root + L"\\Zdjęcia\\2026\\wakacje.jpg", 5); Put(root + L"\\ukryty.txt", 1);
    SetFileAttributesW((root + L"\\ukryty.txt").c_str(), FILE_ATTRIBUTE_HIDDEN);

    std::vector<FileEntry> list;
    CHECK(files::Read(root, false, list) == 0 && list.size() == 5);
    files::Sort(list, SortBy::Name, false);
    CHECK(list[0].name == L"b" && list[1].name == L"Zdjęcia" && list[2].name == L"a.zip" && list[3].name == L"plik2.txt" && list[4].name == L"plik10.txt");
    files::Sort(list, SortBy::Size, true);
    CHECK(list[0].folder && list[2].name == L"plik2.txt" && list[4].name == L"plik10.txt");
    files::Sort(list, SortBy::Type, false);
    CHECK(list[2].name == L"plik2.txt" && list[4].name == L"a.zip");
    list.clear();
    files::Read(root, true, list);
    CHECK(list.size() == 6);
    list.clear();
    CHECK(files::Read(root + L"\\nothing", false, list) != 0 && list.empty());

    std::vector<FileEntry> found;
    files::Search(root, L"waka", false, [] { return true; }, [&](std::vector<FileEntry>&& part) { for (auto& e : part) found.push_back(e); });
    CHECK(found.size() == 1 && found[0].path == root + L"\\Zdjęcia\\2026\\wakacje.jpg" && found[0].size == 5);
    int asked = 0;
    files::Search(root, L"a", false, [&] { return ++asked < 2; }, [](std::vector<FileEntry>&&) {});
    CHECK(asked == 2);
    CHECK(files::FreeName(root, L"plik2.txt") == L"plik2 2.txt" && files::FreeName(root, L"nowy") == L"nowy");

    for (PCWSTR file : {L"\\plik10.txt", L"\\plik2.txt", L"\\a.zip", L"\\Zdjęcia\\2026\\wakacje.jpg", L"\\ukryty.txt"}) DeleteFileW((root + file).c_str());
    for (PCWSTR folder : {L"\\Zdjęcia\\2026", L"\\Zdjęcia", L"\\b", L""}) RemoveDirectoryW((root + folder).c_str());
    std::puts("files: ok");
}
