#include "../src/apps/encoding.h"
#include "../src/apps/text_doc.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int wmain() {
    TextDoc d;
    TextDoc::Change ch;
    d.SetText(L"Ala ma\r\nkota\n\rx");
    CHECK(d.Count() == 5 - 1 && d.Line(1) == L"kota" && d.Line(3) == L"x");
    d.SetText(L"Ala ma kota");
    const long long clean = d.State();

    // Typing is one step of undo.
    TextPos p = d.End();
    for (wchar_t c : std::wstring(L" i psa")) p = d.Replace(p, p, std::wstring(1, c), 1, ch);
    CHECK(d.Line(0) == L"Ala ma kota i psa" && d.State() != clean);
    p = d.Replace(p, p, L"\n", 1, ch);
    CHECK(d.Count() == 2 && ch.removed == 1 && ch.added == 2);
    p = d.Replace(p, p, L"koniec", 1, ch);
    TextPos caret;
    d.Undo(caret);
    CHECK(d.Count() == 1 || d.Line(1).empty());
    while (d.CanUndo()) d.Undo(caret);
    CHECK(d.Text(L"\n") == L"Ala ma kota" && d.State() == clean);
    while (d.CanRedo()) d.Redo(caret);
    CHECK(d.Text(L"\n") == L"Ala ma kota i psa\nkoniec" && caret == d.End());

    // Deleting backwards, letter by letter, is one step too.
    d.SetText(L"abcdef");
    p = {0, 6};
    for (int i = 0; i < 3; i++) { TextPos q = d.Left(p); d.Replace(q, p, L"", 2, ch); p = q; }
    CHECK(d.Line(0) == L"abc");
    d.Undo(caret);
    CHECK(d.Line(0) == L"abcdef" && !d.CanUndo());

    // Across lines, and as a group.
    d.SetText(L"one\ntwo\nthree\nfour");
    CHECK(d.Text({0, 1}, {2, 2}, L"|") == L"ne|two|th");
    d.BeginGroup();
    d.Replace({0, 1}, {2, 2}, L"X\nY", 0, ch);
    CHECK(d.Text(L"|") == L"oX|Yree|four" && ch.line == 0 && ch.removed == 3 && ch.added == 2);
    d.Replace({0, 0}, {0, 1}, L"Q", 0, ch);
    d.EndGroup();
    d.Undo(caret);
    CHECK(d.Text(L"|") == L"one|two|three|four" && !d.CanUndo());

    // Finding wraps around in both directions, and knows Polish letters.
    TextPos a, b;
    d.SetText(L"Żółw i żółw\nżaba");
    CHECK(d.Find(L"żółw", {0, 1}, true, false, a, b) && a == TextPos(0, 7) && b == TextPos(0, 11));
    CHECK(d.Find(L"żółw", {0, 8}, true, false, a, b) && a == TextPos(0, 0));
    CHECK(d.Find(L"żółw", {0, 7}, false, false, a, b) && a == TextPos(0, 0));
    CHECK(d.Find(L"żółw", {0, 0}, false, false, a, b) && a == TextPos(0, 7));
    CHECK(d.Find(L"żółw", {0, 0}, true, true, a, b) && a == TextPos(0, 7));
    CHECK(!d.Find(L"krowa", {0, 0}, true, false, a, b));
    CHECK(TextDoc::Matches(L"aaa AAa", L"aa", false).size() == 2);

    // Words, and characters made of two units.
    d.SetText(L"to jest, test \xD83D\xDE00!");
    CHECK(d.WordRight({0, 0}) == TextPos(0, 3) && d.WordRight({0, 3}) == TextPos(0, 7));
    CHECK(d.WordLeft({0, 9}) == TextPos(0, 7));
    CHECK(d.Right({0, 14}) == TextPos(0, 16) && d.Left({0, 16}) == TextPos(0, 14));
    d.WordAt({0, 4}, a, b);
    CHECK(a.col == 3 && b.col == 7);

    // Random edits, undone completely.
    std::srand(7);
    d.SetText(L"start\nmiddle\nend");
    for (int i = 0; i < 3000; i++) {
        TextPos x = d.Clamp({std::rand() % d.Count(), std::rand() % 12}), y = d.Clamp({x.line + std::rand() % 3, std::rand() % 12});
        if (y < x) std::swap(x, y);
        static const wchar_t* bits[] = {L"", L"a", L"\n", L"xy\nz", L"\n\n", L"word "};
        const int before = d.Count();
        d.Replace(x, y, bits[std::rand() % 6], std::rand() % 3, ch);
        CHECK(d.Count() == before - ch.removed + ch.added);
    }
    const std::wstring after = d.Text(L"\n");
    while (d.CanUndo()) d.Undo(caret);
    CHECK(d.Text(L"\n") == L"start\nmiddle\nend");
    while (d.CanRedo()) d.Redo(caret);
    CHECK(d.Text(L"\n") == after);

    // Encodings survive a round trip.
    const std::wstring text = L"Zażółć gęślą jaźń\r\n\x20AC";
    for (int e = 0; e < 4; e++) {
        bool lossy;
        TextFormat f;
        const std::string bytes = EncodeText(text, (TextFormat::Encoding)e, lossy);
        CHECK(!lossy && DecodeText(bytes, f) == text && f.encoding == e && f.eol == TextFormat::CrLf);
    }
    TextFormat f;
    CHECK(DecodeText("a\nb", f) == L"a\nb" && f.eol == TextFormat::Lf);
    CHECK(DecodeText("a\xFF\xB9z", f).size() == 4 && f.encoding == TextFormat::Ansi);
    bool lossy;
    EncodeText(L"\x4E2D", TextFormat::Ansi, lossy);
    CHECK(lossy);

    // Saving replaces the file as a whole.
    WCHAR folder[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    const std::wstring path = std::wstring(folder) + L"furtheris test ą.txt";
    std::wstring error;
    if (!SaveBytes(path, "first", error)) std::printf("%ls (%lu) %ls\n", error.c_str(), GetLastError(), path.c_str());
    CHECK(SaveBytes(path, "first", error) && ReadFileText(path) == "first");
    CHECK(SaveBytes(path, "second one", error) && ReadFileText(path) == "second one");
    CHECK(GetFileAttributesW((path + L".furtheris-tmp").c_str()) == INVALID_FILE_ATTRIBUTES);
    CHECK(!SaveBytes(L"Z:\\no\\such\\folder\\x.txt", "x", error) && !error.empty());
    DeleteFileW(path.c_str());
    std::puts("text: ok");
}
