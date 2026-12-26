#include "../src/apps/archives.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
int wmain() {
    CHECK(archives::Is(L"Zdjęcia.ZIP") && archives::Is(L"a.tar.gz") && !archives::Is(L"a.txt") && !archives::Is(L"zip"));
    CHECK(archives::Stem(L"a.tar.gz") == L"a" && archives::Stem(L"Moje zdjęcia.zip") == L"Moje zdjęcia" && archives::Stem(L".zip") == L".zip");
    using Parts = std::vector<std::wstring>;
    CHECK(zip::Reader::Safe(L"../../a/./b:c/ ..\\x ") == (Parts{L"a", L"b_c", L" .._x"}) && zip::Reader::Safe(L"/C:/Windows/").size() == 2 && zip::Reader::Safe(L"../").empty());
    WCHAR temp[MAX_PATH], longer[MAX_PATH]; GetTempPathW(MAX_PATH, temp); GetLongPathNameW(temp, longer, MAX_PATH);
    const std::wstring root = files::Join(longer, Format(L"furtheris żółć %u", GetTickCount()));
    CreateDirectoryW(root.c_str(), nullptr);
    const std::wstring a = root + L"\\Zażółć gęślą.txt", b = root + L"\\Folder ąę", c = b + L"\\w środku.txt";
    WriteFileText(a, "one", false); CreateDirectoryW(b.c_str(), nullptr); WriteFileText(c, "two", false);
    std::wstring made, again;
    CHECK(SUCCEEDED(archives::Pack({a, b}, L"Archiwum", made)) && files::NameOf(made) == L"Archiwum.zip" && PathFileExistsW(made.c_str()));
    CHECK(SUCCEEDED(archives::Unpack(made, again)) && files::NameOf(again) == L"Archiwum");
    std::printf("%s\n", ReadFileText(again + L"\\Zażółć gęślą.txt").c_str());
    CHECK(ReadFileText(again + L"\\Zażółć gęślą.txt") == "one" && ReadFileText(again + L"\\Folder ąę\\w środku.txt") == "two");
    // One folder comes out as it is, next to the one that's there.
    CHECK(SUCCEEDED(archives::Pack({b}, L"", made)) && files::NameOf(made) == L"Folder ąę.zip");
    CHECK(SUCCEEDED(archives::Unpack(made, again)) && files::NameOf(again) != L"Folder ąę" && ReadFileText(again + L"\\w środku.txt") == "two" && ReadFileText(c) == "two");
    WriteFileText(root + L"\\zły.zip", "this isn't one", false);
    CHECK(FAILED(archives::Unpack(root + L"\\zły.zip", again)) && !PathIsDirectoryW((root + L"\\zły").c_str()));
    // Many files, a big one, an empty one and an empty folder.
    const std::wstring d = root + L"\\Dużo"; CreateDirectoryW(d.c_str(), nullptr); CreateDirectoryW((d + L"\\pusty").c_str(), nullptr);
    std::string big; for (int i = 0; i < 300000; i++) big += std::to_string(i * 7919LL % 100003) + " ";
    WriteFileText(d + L"\\big.txt", big, false); WriteFileText(d + L"\\zero", "", false);
    for (int i = 0; i < 300; i++) WriteFileText(d + Format(L"\\%d.txt", i), std::string(i, 'x'), false);
    CHECK(SUCCEEDED(archives::Pack({d}, L"", made)) && SUCCEEDED(archives::Unpack(made, again)));
    CHECK(ReadFileText(again + L"\\big.txt", 1 << 24) == big && ReadFileText(again + L"\\299.txt").size() == 299 && PathIsDirectoryW((again + L"\\pusty").c_str()) && PathFileExistsW((again + L"\\zero").c_str()));
    // One bit is wrong.
    std::string bytes = ReadFileText(made, 1 << 24); bytes[bytes.size() / 2] ^= 4; WriteFileText(root + L"\\bad.zip", bytes, false);
    CHECK(FAILED(archives::Unpack(root + L"\\bad.zip", again)));
    std::printf("%ls\n", root.c_str());
    std::puts("archives: ok");
}
