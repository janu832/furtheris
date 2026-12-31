"""Checks that everything in T() has an English version."""
import os, glob, re, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
code = ''.join(open(f, encoding='utf-8').read() for f in glob.glob(root + '/src/**/*.*', recursive=True) if 'english.h' not in f and 'film.h' not in f)
said = set(re.findall(r'\bT\(L"((?:[^"\\]|\\.)*)"\)', code))
said |= set(re.findall(r'\{L"((?:[^"\\]|\\.)*)", L"[^"]*", L"(?:ms-|\w+\.(?:exe|msc))', code))
settings = open(root + '/src/shell/settings_window.h', encoding='utf-8').read().split('~SettingsWindow')[0].split('SettingsWindow() {')[1]
said |= {t for t in re.findall(r'L"((?:[^"\\]|\\.)+)"', settings) if len(t) > 3 and t not in ('Furtheris', 'English', 'Polski')}
said |= set(re.findall(r'return L"(Nazwa [^\n]*?)";', code))
wizard = open(root + '/src/setup/wizard.h', encoding='utf-8').read().split('Steps() {')[1].split('return all')[0]
said |= set(re.findall(r'L"((?:[^"\\]|\\.)+)"', wizard))
corners = open(root + '/src/shell/hot_corners.h', encoding='utf-8').read()
said |= set(re.findall(r'L"((?:[^"\\]|\\.)+)"', corners))
cards = open(root + '/src/widgets/cards.h', encoding='utf-8').read()
for name in ('kNames', 'kAbout'):
    said |= set(re.findall(r'L"((?:[^"\\]|\\.)+)"', cards.split(name + '[kKinds] = {')[1].split('};')[0]))
said |= set(re.findall(r'\{L"([^"]+)", \{', open(root + '/src/glass/canvas.h', encoding='utf-8').read()))
own = open(root + '/src/shell/own_apps.h', encoding='utf-8').read()
said |= set(re.findall(r'\{k\w+, L"\w*", L"([^"]+)"', own)) - {'Furtheris'}
said |= {'Skrót zajął inny program', 'Wyłączone, bo Notatnik przestał działać'}
said -= {'Discord.exe'}  # Files, not words.
have = set(re.findall(r'\{L"((?:[^"\\]|\\.)*)", L"', open(root + '/src/core/english.h', encoding='utf-8').read()))
for t in sorted(said - have): print('MISSING', t)
for t in sorted(have - said): print('unused', t)
sys.exit(bool(said - have))
