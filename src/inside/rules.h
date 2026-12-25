// What changes inside of an app: a part of its window, one of its properties
// by its full name, and the new value, written like in XAML.
#pragma once
#include <windows.h>

struct Rule {
    PCWSTR type;      // The end of the type's name, or "" for any.
    PCWSTR name;      // x:Name, or "" for any.
    PCWSTR property;
    PCWSTR valueType;
    PCWSTR light, dark;
    PCWSTR within = L"";  // In the type of one of the two parts around it.
};

inline constexpr PCWSTR kDouble = L"Windows.Foundation.Double", kCorner = L"Microsoft.UI.Xaml.CornerRadius",
                        kColor = L"Windows.UI.Color", kOpacity = L"Microsoft.UI.Xaml.UIElement.Opacity",
                        kPanelBack = L"Microsoft.UI.Xaml.Controls.Panel.Background",
                        kControlBack = L"Microsoft.UI.Xaml.Controls.Control.Background",
                        kFill = L"Microsoft.UI.Xaml.Shapes.Shape.Fill",
                        kGridLine = L"Microsoft.UI.Xaml.Controls.Grid.BorderThickness",
                        kGridCorner = L"Microsoft.UI.Xaml.Controls.Grid.CornerRadius",
                        kControlCorner = L"Microsoft.UI.Xaml.Controls.Control.CornerRadius",
                        kBrush = L"Microsoft.UI.Xaml.Media.SolidColorBrush", kThickness = L"Microsoft.UI.Xaml.Thickness",
                        kMargin = L"Microsoft.UI.Xaml.FrameworkElement.Margin", kMaxWidth = L"Microsoft.UI.Xaml.FrameworkElement.MaxWidth",
                        kBrushColor = L"Microsoft.UI.Xaml.Media.SolidColorBrush.Color";

inline constexpr Rule kNotepadRules[] = {
    // Tabs are pills, without lines around them.
    {L".Grid", L"TabContainer", kGridCorner, kCorner, L"13,13,13,13", L"13,13,13,13"},
    {L".Border", L"LeftBottomBorderLine", kOpacity, kDouble, L"0", L"0"},
    {L".Border", L"RightBottomBorderLine", kOpacity, kDouble, L"0", L"0"},
    {L".Border", L"BottomBorderLine", kOpacity, kDouble, L"0", L"0"},
    {L".Border", L"TabSeparator", kOpacity, kDouble, L"0", L"0"},
    // Room for the three window buttons.
    {L".TabView", L"Tabs", kMargin, kThickness, L"34,0,0,0", L"34,0,0,0"},
    // One sheet of glass, without lines between the bars and the paper.
    {L".Grid", L"RootContainer", kPanelBack, kBrush, L"#00FFFFFF", L"#00FFFFFF", L".MainMenuBar"},
    {L".Rectangle", L"", kOpacity, kDouble, L"0", L"0", L".MainMenuBar"},
    {L".Grid", L"RootGrid", kPanelBack, kBrush, L"#00FFFFFF", L"#00FFFFFF", L".StatusBar"},
    {L".Border", L"", kOpacity, kDouble, L"0", L"0", L".StatusBar"},
    {L".Rectangle", L"SeparatorRect", kOpacity, kDouble, L"0", L"0"},
    {L"NotepadXamlUI.ScrollBar", L"", kControlBack, kBrush, L"#00FFFFFF", L"#00FFFFFF"},
    {L".ScrollViewer", L"ScrollViewer", kControlBack, kBrush, L"#00FFFFFF", L"#00FFFFFF", L"NotepadXamlUI.ScrollBar"},
    // Round buttons.
    {L".Button", L"CloseButton", kControlCorner, kCorner, L"10,10,10,10", L"10,10,10,10"},
    {L".Button", L"AddButton", kControlCorner, kCorner, L"13,13,13,13", L"13,13,13,13"},
    {L".RepeatButton", L"ScrollIncreaseButton", kControlCorner, kCorner, L"13,13,13,13", L"13,13,13,13"},
    {L".RepeatButton", L"ScrollDecreaseButton", kControlCorner, kCorner, L"13,13,13,13", L"13,13,13,13"},
};

// The app chooses the brush of the open tab itself. So the brush gets another
// color, wherever it's used: glass instead of paper.
struct Tint {
    PCWSTR type, name, property;
    PCWSTR light, dark;
};
inline constexpr Tint kNotepadTints[] = {
    {L".Grid", L"TabContainer", kPanelBack, L"#96FFFFFF", L"#30FFFFFF"},
};

inline bool EndsWith(PCWSTR text, PCWSTR with) {
    const size_t all = wcslen(text), end = wcslen(with);
    return all >= end && wcscmp(text + all - end, with) == 0;
}
template <class R>
inline bool Fits(const R& rule, PCWSTR type, PCWSTR name) {
    return EndsWith(type, rule.type) && (!rule.name[0] || wcscmp(name, rule.name) == 0);
}

// File Explorer. The list of files isn't made of such parts, and stays as it is.
inline constexpr Rule kExplorerRules[] = {
    {L".TabViewItem", L"", kControlCorner, kCorner, L"13,13,13,13", L"13,13,13,13"},
    {L".Path", L"SelectedBackgroundPath", kFill, kBrush, L"#96FFFFFF", L"#30FFFFFF"},
    {L".Border", L"LeftBottomBorderLine", kOpacity, kDouble, L"0", L"0"},
    {L".Border", L"RightBottomBorderLine", kOpacity, kDouble, L"0", L"0"},
    {L".Border", L"BottomBorderLine", kOpacity, kDouble, L"0", L"0"},
    {L".Border", L"TabSeparator", kOpacity, kDouble, L"0", L"0"},
    {L".Grid", L"TabContainerGrid", kMargin, kThickness, L"74,0,0,0", L"74,0,0,0"},
    {L".Grid", L"NavigationBarControlGrid", kPanelBack, kBrush, L"#00FFFFFF", L"#00FFFFFF"},
    {L".Border", L"BarBackgroundBorder", kOpacity, kDouble, L"0", L"0"},
    // The bar with the commands: three parts on top of each other, all with a color.
    {L".Grid", L"", kPanelBack, kBrush, L"#00FFFFFF", L"#00FFFFFF", L"FileExplorerExtensions.CommandBarControl"},
    {L".Grid", L"", kGridLine, kThickness, L"0,0,0,0", L"0,0,0,0", L"FileExplorerExtensions.CommandBarControl"},
    {L".CommandBar", L"", kControlBack, kBrush, L"#00FFFFFF", L"#00FFFFFF"},
    {L".Grid", L"ContentRoot", kPanelBack, kBrush, L"#00FFFFFF", L"#00FFFFFF", L".CommandBar"},
    // Pages that aren't folders.
    {L".Grid", L"HomeViewRootGrid", kPanelBack, kBrush, L"#30FFFFFF", L"#10FFFFFF"},
    {L".Button", L"CloseButton", kControlCorner, kCorner, L"10,10,10,10", L"10,10,10,10"},
    {L".Button", L"AddButton", kControlCorner, kCorner, L"13,13,13,13", L"13,13,13,13"},
};

// An app that we know.
struct App {
    PCWSTR window;  // The class of its windows.
    const Rule* rules;
    size_t ruleCount;
    const Tint* tints;
    size_t tintCount;
    // Its text is on a paper of its own, and all the rest in windows without
    // anything from GDI. So what's behind them can be wiped.
    bool papers;
};
inline constexpr App kApps[] = {
    {L"Notepad", kNotepadRules, sizeof(kNotepadRules) / sizeof(Rule), kNotepadTints, sizeof(kNotepadTints) / sizeof(Tint), true},
    {L"CabinetWClass", kExplorerRules, sizeof(kExplorerRules) / sizeof(Rule), nullptr, 0, false},
};
inline const App* AppOf(HWND window) {
    WCHAR name[32] = L"";
    GetClassNameW(window, name, 32);
    for (const App& app : kApps) {
        if (wcscmp(name, app.window) == 0) {
            return &app;
        }
    }
    return nullptr;
}
