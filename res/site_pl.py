"""Makes site/pl/index.html, the Polish website, out of site/index.html.

Run it after every change of the English one: python3 res/site_pl.py
With --check it only tells whether that was forgotten.
"""
import html.parser, os, re, sys

WORDS = [
    # The head and the bar
    ('<html lang="en">', '<html lang="pl">'),
    ('Furtheris rebuilds the Windows 11 desktop: a dock, a menu bar, widgets, ten apps of its own and one glass style across all of it. Free.', 'Furtheris buduje pulpit Windows 11 od nowa: dok, pasek menu, widżety, dziesięć własnych aplikacji i jeden szklany styl we wszystkim. Za darmo.'),
    ('Furtheris: all of Windows, in glass', 'Furtheris: cały Windows ze szkła'),
    ('A free rebuild of the Windows 11 desktop. It asks before every change.', 'Pulpit Windows 11 zbudowany od nowa, za darmo. Pyta przed każdą zmianą.'),
    ('<a href="#choose">What changes</a><a href="#undo">Undo</a><a href="#questions">Questions</a><a href="#code">Code and bugs</a><a href="pl/" lang="pl" hreflang="pl">Polski</a>',
     '<a href="#choose">Co się zmienia</a><a href="#undo">Cofanie</a><a href="#questions">Pytania</a><a href="#code">Kod i błędy</a><a href="../" lang="en" hreflang="en">English</a>'),
    ('Furtheris.exe">Download</a>', 'Furtheris.exe">Pobierz</a>'),
    ('Download for Windows 11', 'Pobierz na Windows 11'),
    # The top
    ('All of Windows, in glass.', 'Cały Windows ze szkła.'),
    ('One file. It asks before every change, and everything can be undone.', 'Jeden plik. Pyta przed każdą zmianą i wszystko da się cofnąć.'),
    ('A Windows desktop with Furtheris: windows fly out of the dock, all windows side by side, all apps, widgets, and the switch from dark to light', 'Pulpit Windows z Furtheris: okna wylatują z doku, wszystkie okna obok siebie, wszystkie aplikacje, widżety i przejście z ciemnego motywu na jasny'),
    ("Recorded on a real PC with version 0.17.7. The apps in the dock are examples, apart from Furtheris' own.", 'Nagrane na prawdziwym komputerze w wersji 0.17.7. Filmy i zrzuty są po angielsku, ale program mówi też po polsku. Aplikacje w doku to przykłady, poza tymi od Furtheris.'),
    # What changes
    ('You choose what changes', 'Ty wybierasz, co się zmieni'),
    ('The installer asks about each part. Say yes to one, or to everything at once.', 'Instalator pyta o każdą część. Zgódź się na jedną albo na wszystko naraz.'),
    ('aria-label="Installer screens"', 'aria-label="Ekrany instalatora"'),
    ('>Welcome<', '>Powitanie<'), ('>Dock and menu bar<', '>Dok i pasek menu<'), ('>Our own apps<', '>Własne aplikacje<'),
    ("The first installer screen: I'll ask about each change separately. Nothing gets deleted, and everything can be undone.", 'Pierwszy ekran instalatora: o każdą zmianę zapytam osobno. Nic nie zostanie usunięte i wszystko da się cofnąć.'),
    ('The installer asks about the dock and menu bar, with the buttons Keep the taskbar and Turn on', 'Instalator pyta o dok i pasek menu. Można zostawić pasek zadań albo je włączyć'),
    ('The installer asks about Files, Notepad and Settings, with the buttons Keep the Windows apps and Turn on', 'Instalator pyta o Pliki, Notatnik i Ustawienia. Można zostawić programy Windows albo włączyć własne'),
    # The dock
    ('A dock with four looks', 'Dok w czterech stylach'),
    ('Every icon sits on its own piece of glass: in color, dark, clear or tinted. Any app you have, not just a chosen few.', 'Każda ikona leży na własnym kawałku szkła: kolorowym, ciemnym, przezroczystym albo zabarwionym. Dotyczy to każdej aplikacji, a nie kilku wybranych.'),
    ('The dock growing under the pointer, in four icon styles', 'Dok powiększający się pod kursorem, w czterech stylach ikon'),
    ('aria-label="Icon style"', 'aria-label="Styl ikon"'),
    ('>Color<', '>Kolorowe<'), ('>Dark<', '>Ciemne<'), ('>Clear<', '>Przezroczyste<'), ('>Tinted<', '>Zabarwione<'),
    ('Example apps. Your dock shows your own.', 'Przykładowe aplikacje. W Twoim doku będą Twoje.'),
    ('A folder of pictures opening above the dock', 'Folder ze zdjęciami otwierający się nad dokiem'),
    ('Folders open in it', 'Foldery otwierają się w nim'),
    ('Look inside a folder and open a file, without a window.', 'Zajrzyj do folderu i otwórz plik bez otwierania okna.'),
    ('The dock moving from the bottom of the screen to the left side', 'Dok przechodzący z dołu ekranu na lewą stronę'),
    ('It goes where you want', 'Stoi tam, gdzie chcesz'),
    ('At the bottom, on the left or on the right. It can also hide by itself.', 'Na dole, po lewej albo po prawej. Może się też sam chować.'),
    # Windows
    ('Find any window', 'Znajdź każde okno'),
    ('See them all at once, switch between them, let them fly into the dock, or keep the others waiting on the side.', 'Zobacz wszystkie naraz, przełączaj się między nimi, chowaj je do doku albo trzymaj resztę z boku.'),
    ('Nine open windows shown side by side, then Alt+Tab, then windows flying out of the dock and back, then one window in the middle with the others as small tilted previews on the left', 'Dziewięć otwartych okien obok siebie, potem Alt+Tab, potem okna wylatujące z doku i wracające do niego, a na końcu jedno okno na środku i reszta jako małe pochylone podglądy po lewej'),
    ('aria-label="What to see"', 'aria-label="Co pokazać"'),
    ('>All windows<', '>Wszystkie okna<'), ('>Into the dock<', '>Do doku<'), ('>On the side<', '>Z boku<'),
    ("'All open windows, side by side. A corner of the screen can do it too, if you want.'", "'Wszystkie otwarte okna obok siebie. Jeśli chcesz, wystarczy też róg ekranu.'"),
    ("'One icon for each app. Hold Alt, tap Tab and let go on the one you want.'", "'Jedna ikona na aplikację. Przytrzymaj Alt, naciskaj Tab i puść na tej, której szukasz.'"),
    ("'A window you minimize flies into the dock and waits there as a small picture.'", "'Zminimalizowane okno wlatuje do doku i czeka tam jako mały obrazek.'"),
    ("'One window in the middle, the others live on the left. Click one to swap them. It’s off until you turn it on in the settings.'", "'Jedno okno na środku, reszta czeka po lewej. Kliknij któreś, żeby je zamienić. Włączysz to w ustawieniach.'"),
    # The island
    ("An island for what's going on", 'Wyspa na to, co się dzieje'),
    ('What plays now, the volume, a timer or the charger, at the top of the screen. Point at it for the player, or to set the volume of each app.', 'Muzyka, głośność, minutnik albo ładowarka u góry ekranu. Najedź na nią, a zobaczysz odtwarzacz albo ustawisz głośność każdej aplikacji.'),
    ('The island at the top of the screen opening into a music player and into the volume of each app, then with a timer next to it', 'Wyspa u góry ekranu rozwija się w odtwarzacz i w głośność poszczególnych aplikacji, a potem ma obok minutnik'),
    # The bar
    ('One bar at the top', 'Jeden pasek u góry'),
    ('The menus of the app in front, the weather, sound, network and the clock. The small icons from the corner of the taskbar are there too.', 'Menu aktywnej aplikacji, pogoda, dźwięk, sieć i zegar. Są tam też małe ikony z rogu paska zadań.'),
    ('The control center opening, the sound going down, and everything changing from dark to light', 'Otwiera się centrum sterowania, dźwięk cichnie, a wszystko przechodzi z ciemnego na jasne'),
    ('>Control center<', '>Centrum sterowania<'),
    ('Wi-Fi, sound, brightness, music, screenshots, and light or dark. Each on its own piece of glass.', 'Wi-Fi, dźwięk, jasność, muzyka, zrzuty ekranu i motyw. Każde na własnym kawałku szkła.'),
    ('A click on the clock opening a calendar with notifications under it', 'Kliknięcie zegara otwiera kalendarz, a pod nim powiadomienia'),
    ('Notifications next to the calendar', 'Powiadomienia przy kalendarzu'),
    ('Click the clock to see what you missed.', 'Kliknij zegar, żeby zobaczyć, co Cię ominęło.'),
    ('Your apps up there, too', 'Twoje aplikacje też'),
    ('Search for any app and pin it to the bar. Its icon turns into one color, so the bar stays calm.', 'Wyszukaj dowolną aplikację i przypnij ją do paska. Jej ikona robi się jednokolorowa, więc pasek pozostaje spokojny.'),
    ('A search for music and for mail in the list of the menu bar, and both icons appearing next to the clock', 'Szukanie muzyki i poczty na liście paska menu, po czym obie ikony pojawiają się obok zegara'),
    # Apps and the search
    ('Every app, one key away', 'Wszystkie aplikacje pod jednym klawiszem'),
    ('Press the Windows key and all your apps fill the screen.', 'Naciśnij klawisz Windows, a aplikacje wypełnią ekran.'),
    ('A full screen grid of app icons, then a search for cal', 'Siatka ikon aplikacji na całym ekranie, a potem szukanie „cal”'),
    ('Example apps, apart from the ten of Furtheris.', 'Przykładowe aplikacje, poza dziesięcioma od Furtheris.'),
    ('Just start typing', 'Po prostu zacznij pisać'),
    ('Apps, files, settings, sums, units and what you copied, from one place.', 'Aplikacje, pliki, ustawienia, obliczenia, jednostki i skopiowane rzeczy w jednym miejscu.'),
    ('The search panel turning 25 miles into 40.234 km, then finding apps, then a picture', 'Wyszukiwarka zamienia 25 mil na 40,234 km, potem znajduje aplikacje, a potem zdjęcie'),
    ('<kbd>Space</kbd>', '<kbd>Spacja</kbd>'), ('<h3>Search</h3>', '<h3>Szukanie</h3>'),
    ('Write “25 miles” and the kilometers are there. Write part of a name and press Enter to open it.', 'Wpisz „25 mil”, a od razu zobaczysz kilometry. Wpisz kawałek nazwy i naciśnij Enter, żeby coś otworzyć.'),
    ('A list of texts that were copied before, with one being picked', 'Lista skopiowanych wcześniej tekstów i wybór jednego z nich'),
    ('What you copied', 'Historia schowka'),
    ("All of it, with a search. It's only kept in memory and never written to the disk.", 'Wszystko, co kopiujesz, razem z wyszukiwaniem. Jest tylko w pamięci i nigdy nie trafia na dysk.'),
    # Its own apps
    ('Ten apps of its own', 'Dziesięć własnych aplikacji'),
    ('They look like one family. The Windows versions are hidden, not deleted.', 'Wyglądają jak jedna rodzina. Wersje z Windows są ukryte, a nie usunięte.'),
    ('aria-label="Apps"', 'aria-label="Aplikacje"'),
    ('>Files<', '>Pliki<'), ('>Notepad<', '>Notatnik<'), ('>Preview<', '>Podgląd<'), ('>Calendar<', '>Kalendarz<'), ('>Weather<', '>Pogoda<'), ('>Reminders<', '>Przypomnienia<'),
    ('>Clock<', '>Zegar<'), ('>Calculator<', '>Kalkulator<'), ('>Activity Monitor<', '>Monitor aktywności<'), ('>Settings<', '>Ustawienia<'),
    ('The ten apps of Furtheris, one after another', 'Dziesięć aplikacji Furtheris, jedna po drugiej'),
    ('Opens instead of File Explorer, also when you save a file. Press Space to look into one without opening it.', 'Otwierają się zamiast Eksploratora, także przy zapisywaniu pliku. Spacja pokazuje plik bez otwierania.'),
    ('Tabs, find and replace, and your text is still there after you close it.', 'Karty, znajdowanie i zamiana, a tekst zostaje nawet po zamknięciu.'),
    ('Pictures and PDFs. The arrow keys go to the next one in the folder.', 'Zdjęcia i pliki PDF. Strzałki przechodzą do następnego zdjęcia w folderze.'),
    ('The month or the week, with a reminder before an event starts.', 'Miesiąc albo tydzień, z przypomnieniem przed wydarzeniem.'),
    ('The next hours and ten days, for any city.', 'Najbliższe godziny i dziesięć dni, dla dowolnego miasta.'),
    ('Write “tomorrow 15:00 call mum” and it sets the time.', 'Wpisz „jutro 15:00 zadzwonić do mamy”, a godzina ustawi się sama.'),
    ('Cities, alarms, a stopwatch and timers. A timer also shows on the island.', 'Miasta, alarmy, stoper i minutniki. Minutnik widać też na wyspie.'),
    ('For quick sums. You can use the keyboard too.', 'Do szybkich obliczeń, także z klawiatury.'),
    ('What uses the processor, the memory and the disk, and a way to end it.', 'Co zajmuje procesor, pamięć i dysk. Możesz to od razu zakończyć.'),
    ('Real Windows settings, arranged so you can find them.', 'Prawdziwe ustawienia Windows, ułożone tak, żeby dało się je znaleźć.'),
    # Widgets
    ('Widgets, right on the wallpaper', 'Widżety prosto na tapecie'),
    ('Sixteen of them. Just drag one out.', 'Jest ich szesnaście. Wystarczy przeciągnąć.'),
    ('The widget gallery opening, and a calendar being dragged out of it onto the desktop', 'Otwiera się galeria widżetów, a kalendarz zostaje przeciągnięty z niej na pulpit'),
    ('Clock, music, calendar, weather, stocks, reminders, notes, battery, system load, timer, countdown, photo and world clock.', 'Zegar, muzyka, kalendarz, pogoda, giełda, przypomnienia, notatki, bateria, obciążenie systemu, minutnik, odliczanie, zdjęcie i zegar świata.'),
    ('Clock and music, in eleven looks', 'Zegar i muzyka w jedenastu stylach'),
    ('Four clocks and seven players, in eight colors of glass or in the colors of the cover.', 'Cztery zegary i siedem odtwarzaczy, w ośmiu kolorach szkła albo w kolorach okładki.'),
    ('A large clock made of glass digits', 'Duży zegar ze szklanych cyfr'), ('A round clock with hands', 'Okrągły zegar ze wskazówkami'),
    ('A glass clock with the hours above the minutes', 'Szklany zegar z godziną nad minutami'), ('A clock on a glass card', 'Zegar na szklanej karcie'),
    ('A tall player in the colors of the cover', 'Wysoki odtwarzacz w kolorach okładki'), ('A round player with the progress around it', 'Okrągły odtwarzacz z postępem dookoła'),
    ('A wide player with playback buttons', 'Szeroki odtwarzacz z przyciskami'), ('A small square player', 'Mały kwadratowy odtwarzacz'),
    ('A player on a glass card', 'Odtwarzacz na szklanej karcie'), ('A slim player in one line', 'Wąski odtwarzacz w jednej linii'), ('A player on the cover of the album', 'Odtwarzacz na okładce albumu'),
    # Other windows, the pointer, the glass, the theme
    ('Old apps, too', 'Stare programy też'),
    ('Windows of other apps can get the same title bar. Any app can be left out.', 'Okna innych programów mogą dostać taki sam pasek tytułu. Każdy program można pominąć.'),
    ('A plain old window getting a new title bar when the option is turned on', 'Zwykłe stare okno dostaje nowy pasek tytułu po włączeniu tej opcji'),
    ('The glass pointer moving over a picture and bending what is beneath it', 'Szklany kursor przesuwa się po zdjęciu i załamuje to, co jest pod nim'),
    ('A pointer made of glass', 'Kursor ze szkła'),
    ('A glass pointer that blurs as it moves.', 'Szklana strzałka, która rozmywa się w ruchu.'),
    ('Move your mouse over this text to try a small web version of it.', 'Najedź myszą na ten tekst, żeby wypróbować jego małą wersję.'),
    ('Set the glass yourself', 'Ustaw szkło po swojemu'),
    ('How clear it is, how much it bends and how much shows through in the apps. Everything changes while you drag.', 'Jak bardzo jest przezroczyste, jak mocno załamuje i ile widać przez nie w aplikacjach. Wszystko zmienia się podczas przesuwania.'),
    ('Furtheris settings on glass, with sliders for clear glass, refraction and opacity', 'Ustawienia Furtheris na szkle, z suwakami przezroczystości, załamania i krycia'),
    ('Light or dark', 'Jasny albo ciemny'),
    ('One click switches everything. Drag across the desktop to compare them. The color of buttons and switches is yours to pick, out of seven.', 'Jedno kliknięcie zmienia wszystko. Przeciągnij po pulpicie, żeby porównać oba motywy. Kolor przycisków i przełączników też wybierasz, z siedmiu.'),
    ('The desktop with the control center in dark mode', 'Pulpit z centrum sterowania w ciemnym motywie'), ('The same desktop in light mode', 'Ten sam pulpit w jasnym motywie'),
    ('Compare dark and light mode', 'Porównaj ciemny i jasny motyw'),
    # Undo and what's next
    ('Everything can be undone', 'Wszystko da się cofnąć'),
    ('Quit, and the taskbar and Start menu are back at once. Uninstall it like any other app. Your wallpaper stays yours, and your files are never touched.', 'Zamknij Furtheris, a pasek zadań i menu Start od razu wrócą. Odinstalujesz go jak każdy inny program. Tapeta zostaje Twoja, a pliki są nietknięte.'),
    ('Quits Furtheris at any time. After a crash the taskbar comes back by itself.', 'Zamyka Furtheris w każdej chwili. Gdyby program się wysypał, pasek zadań wróci sam.'),
    ("What's next", 'Co dalej'), ('These are plans, without dates.', 'To plany, bez dat.'),
    ('<b>First</b>Tests on more PCs, with two screens and on laptops. So far it has mostly run on one.', '<b>Najpierw</b>Testy na większej liczbie komputerów, z dwoma ekranami i na laptopach. Na razie działał głównie na jednym.'),
    ('<b>Then</b>Version 1.0, when nothing big is left to fix', '<b>Potem</b>Wersja 1.0, gdy nie zostanie nic dużego do naprawy'),
    # Code
    ('Free today.<br>Free forever.', 'Darmowy dziś.<br>Darmowy zawsze.'),
    ('Made by one person and AI', 'Robią go jedna osoba i AI'),
    ("Yes, it's vibecoded. AI writes the code, a person decides what gets built and tries it out. We'd rather tell you than have you guess.", 'Tak, to vibecoding. AI pisze kod, a człowiek decyduje, co powstaje, i to sprawdza. Wolimy powiedzieć to wprost, niż żeby ktoś zgadywał.'),
    ("Furtheris is meant to stand next to the paid ones, not below them. That's the bar for every detail: the glass, the motion, the ten apps. We think it's the free one worth your time. Try it and judge for yourself.", 'Furtheris ma stać obok płatnych programów, a nie pod nimi. Taką poprzeczkę ma każdy szczegół: szkło, ruch i dziesięć aplikacji. Naszym zdaniem to darmowy program wart Twojego czasu. Wypróbuj go i oceń.'),
    ('All of it is free. No trial, no “pro” version, no subscription, no ads and no account. Everyone gets the whole program, and every update too.', 'Całość jest za darmo. Bez okresu próbnego, wersji „pro”, abonamentu, reklam i konta. Każdy dostaje cały program i każdą aktualizację.'),
    ('Found a bug?', 'Coś nie działa?'),
    ('This is an early version, so reports help a lot. Say what happened and add a screenshot.', 'To wczesna wersja, więc zgłoszenia bardzo pomagają. Napisz, co się stało, i dodaj zrzut ekranu.'),
    ('Report a bug', 'Zgłoś błąd'), ('Want to change something?', 'Chcesz coś zmienić?'),
    ('The code is on GitHub under the GPL-3.0 license. Vibecoded fixes are welcome too.', 'Kod jest na GitHubie na licencji GPL-3.0. Poprawki napisane z AI też są mile widziane.'),
    ('Open the repo', 'Otwórz kod'), ('Want to chip in?', 'Chcesz się dorzucić?'),
    ("Donations are optional and won't unlock anything. Everyone gets the same program.", 'Wpłaty są dobrowolne i niczego nie odblokowują. Każdy dostaje ten sam program.'),
    ('>Donate<', '>Wesprzyj<'),
    # Questions
    ('Before you install it', 'Zanim go zainstalujesz'),
    ('Does it change Windows itself?', 'Czy zmienia sam Windows?'),
    ('No Windows file is replaced. Furtheris hides the taskbar and puts its own dock, menu bar and apps in front. You can turn off each part in the settings.', 'Żaden plik Windows nie jest podmieniany. Furtheris chowa pasek zadań i pokazuje własny dok, pasek menu i aplikacje. Każdą część wyłączysz w ustawieniach.'),
    ('Do I need administrator rights?', 'Czy potrzebuję uprawnień administratora?'), ('No. It installs for your user only.', 'Nie. Instaluje się tylko dla Twojego konta.'),
    ('What about games?', 'A co z grami?'),
    ('While a game fills the screen, Furtheris draws nothing, gives its memory back and leaves the Windows key alone.', 'Gdy gra zajmuje cały ekran, Furtheris nic nie rysuje, oddaje pamięć i nie rusza klawisza Windows.'),
    ('Can I record or stream it?', 'Czy mogę to nagrywać albo streamować?'),
    ('Yes. Set “Visible in screenshots and videos” to “Always”, and recordings and streams show all of it, the glass pointer too.', 'Tak. Ustaw „Widoczne na zrzutach i nagraniach” na „Zawsze”, a na nagraniach i streamach będzie widać wszystko, także szklany kursor.'),
    ('Does it send anything?', 'Czy coś wysyła?'),
    ('There is no account, and nothing is collected about you. It goes online for three things. The weather comes from Open-Meteo, which gets your place rounded to about a kilometer. Prices come from Yahoo, but only if you put the stocks widget on the desktop. And once a day it asks GitHub for a newer version, which you can switch off.',
     'Nie ma konta i nic o Tobie nie jest zbierane. Program łączy się z internetem w trzech sprawach. Pogoda pochodzi z Open-Meteo, które dostaje Twoje miejsce zaokrąglone do około kilometra. Kursy pochodzą z Yahoo, ale tylko wtedy, gdy masz na pulpicie widżet giełdy. Raz dziennie program pyta też GitHub o nowszą wersję, co można wyłączyć.'),
    ('Who sees my notifications and what I copy?', 'Kto widzi moje powiadomienia i schowek?'),
    ('Only you. Notifications are read on your PC and stay there. The clipboard history is kept in memory and is gone when you quit.', 'Tylko Ty. Powiadomienia są odczytywane na Twoim komputerze i na nim zostają. Historia schowka jest w pamięci i znika po zamknięciu programu.'),
    ('Will it always be free?', 'Czy zawsze będzie darmowy?'),
    ("Yes. There is no paid version, no subscription and nothing held back for money. Donations are welcome and won't unlock anything, because there is nothing left to unlock.", 'Tak. Nie ma płatnej wersji, abonamentu ani niczego schowanego za opłatą. Wpłaty są mile widziane, ale niczego nie odblokują, bo nie ma już czego odblokować.'),
    # Download and the foot
    ('alt="Furtheris logo"', 'alt="Logo Furtheris"'), ('Get Furtheris', 'Pobierz Furtheris'),
    ('One file. It asks before every change.', 'Jeden plik. Pyta przed każdą zmianą.'),
    ('Version <!--version-->', 'Wersja <!--version-->'),
    ('22H2 or newer, 64-bit (x64)', '22H2 lub nowszy, 64-bitowy (x64)'), ('Under 7 MB', 'Poniżej 7 MB'), ('A single .exe in English and Polish', 'Jeden plik .exe, po polsku i angielsku'),
    ('C++ and Direct3D', 'C++ i Direct3D'), ('No Electron and no browser inside', 'Bez Electrona i bez przeglądarki w środku'),
    ('Furtheris, GPL-3.0 license', 'Furtheris, licencja GPL-3.0'),
    ("Furtheris is an independent project and isn't affiliated with Microsoft or Apple.", 'Furtheris to niezależny projekt, niezwiązany z firmami Microsoft i Apple.'),
    ('<a href="pl/" lang="pl" hreflang="pl">Po polsku</a>', '<a href="../" lang="en" hreflang="en">In English</a>'),
    # AirPods, the phone, what the bar can do, and how to get it
    ('media/phone.webp', 'media/phone-pl.webp'),
    ('Works with your AirPods and phone',
     'Dogaduje się z AirPods i telefonem'),
    ('Open the case next to your PC and a card shows the battery of each side and of the case. One button connects them.',
     'Otwórz etui obok komputera, a karta pokaże baterię obu słuchawek i etui. Połączysz je jednym przyciskiem.'),
    ('AirPods Pro, their case and AirPods Max turning slowly, as Furtheris draws them',
     'AirPods Pro, ich etui i AirPods Max obracają się powoli, tak jak rysuje je Furtheris'),
    ('They turn like this on the card. Your PC needs Bluetooth.',
     'Tak obracają się na karcie. Komputer musi mieć Bluetooth.'),
    ('Photos from your phone, without a cable',
     'Zdjęcia z telefonu bez kabla'),
    ('Scan a code with the camera of an iPhone or an Android phone and pick what to send. The island asks if you want it, and the file lands in Downloads. There is no app to install.',
     'Zeskanuj kod aparatem iPhone’a albo telefonu z Androidem i wybierz, co wysłać. Wyspa zapyta, czy przyjąć plik, i zapisze go w Pobranych. Nie trzeba instalować żadnej aplikacji.'),
    ('Files go straight over your own network, encrypted, and never through the internet. Sending from the PC to the phone is there as well, but it is new and less tested. This is our own version of AirDrop, not the one from Apple.',
     'Pliki idą prosto przez Twoją sieć, zaszyfrowane, i nigdy przez internet. Wysyłanie z komputera na telefon też jest, ale to nowość, mniej sprawdzona. To nasza wersja AirDropa, a nie ta od Apple.'),
    ('The page that opens on the phone: connected to My PC, with the buttons Photos and videos, and Files',
     'Strona, która otwiera się na telefonie: połączono z moim komputerem, przyciski Zdjęcia i filmy oraz Pliki'),
    ('Screenshots and recordings',
     'Zrzuty i nagrania ekranu'),
    ('Win+Shift+5 opens a bar of our own. Take the whole screen, a window or a part of it, as a picture or a film with sound.',
     'Win+Shift+5 otwiera własny pasek. Złap cały ekran, okno albo fragment, jako zdjęcie albo film z dźwiękiem.'),
    ('Quiet when you want it',
     'Cisza, kiedy chcesz'),
    ('Do Not Disturb silences notifications for an hour, until the morning or until you turn it off.',
     'Tryb Nie przeszkadzać wycisza powiadomienia na godzinę, do rana albo do wyłączenia.'),
    ('Wi-Fi, Bluetooth and screens',
     'Wi-Fi, Bluetooth i ekrany'),
    ('Join a network, connect headphones or mirror the screen right from the bar, in glass panels instead of Windows settings.',
     'Połącz się z siecią, podłącz słuchawki albo powiel ekran prosto z paska, w szklanych panelach zamiast ustawień Windows.'),
    ('Warmer colors in the evening. You set how warm they get and when they start.',
     'Cieplejsze kolory wieczorem. Ustawiasz, jak ciepłe mają być i od kiedy.'),
    ('The button saves the file right away. You don’t need GitHub or an account.',
     'Przycisk od razu zapisuje plik. Nie potrzebujesz GitHuba ani konta.'),
    ('How to open it',
     'Jak go otworzyć'),
    ('Notifications show up there too. In a Discord call it keeps your microphone button and the way back to the channel.',
     'Pokazuje też powiadomienia. Podczas rozmowy na Discordzie ma przycisk mikrofonu i powrót na kanał.'),
    ('It downloads right away, without going through GitHub.',
     'Pobiera się od razu, bez wchodzenia na GitHuba.'),
    ('Open the file',
     'Otwórz plik'),
    ('Furtheris.exe is in your Downloads folder. If the browser asks, choose to keep it.',
     'Furtheris.exe jest w folderze Pobrane. Jeśli przeglądarka zapyta, wybierz zachowanie pliku.'),
    ('If Windows shows a warning',
     'Gdy Windows pokaże ostrzeżenie'),
    ('Click “More info”, then “Run anyway”. It shows up because the file isn’t digitally signed.',
     'Kliknij „Więcej informacji”, a potem „Uruchom mimo to”. Pojawia się, bo plik nie ma podpisu cyfrowego.'),
    ('Choose what you want',
     'Wybierz, co chcesz'),
    ('Furtheris asks about each change. Later it tells you about new versions by itself.',
     'Furtheris zapyta o każdą zmianę. O nowych wersjach powie Ci potem sam.'),
    ('Expect some bugs.',
     'Mogą się trafić błędy.'),
    ("'Play video':'Pause video'", "'Odtwórz film':'Zatrzymaj film'"),
]
SAME = {'Furtheris', 'Night Shift', 'Win', 'Tab', 'Alt', 'Ctrl', 'Shift', 'Q', 'V', 'W', 'Alt+Tab', 'Windows 11', 'Polski', 'English'}


class Seen(html.parser.HTMLParser):
    """Everything that a reader sees or hears."""
    def __init__(self, text):
        super().__init__()
        self.said, self.off = [], 0
        self.feed(text)
    def handle_starttag(self, tag, attrs):
        self.off += tag in ('script', 'style')
        self.said += [v for k, v in attrs if k in ('alt', 'aria-label') and v]
    def handle_endtag(self, tag):
        self.off -= tag in ('script', 'style')
    def handle_data(self, data):
        if not self.off and re.search('[A-Za-z]', data):
            self.said.append(data.strip())


root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
english = open(root + '/site/index.html', encoding='utf-8').read()
text = re.sub(r'<meta name="claude:search"[^\n]*\n', '', english)
wrong = []
for a, b in sorted(WORDS, key=lambda w: -len(w[0])):
    if a not in text:
        wrong.append('NOT THERE ' + a)
    text = text.replace(a, b)
text = re.sub(r'((?:src|srcset|poster|href)="|url\(|,)(media/|mark\.svg|logo\.png|favicon\.ico)', r'\1../\2', text)
text = text.replace('rel="canonical" href="https://janu832.github.io/furtheris/"', 'rel="canonical" href="https://janu832.github.io/furtheris/pl/"')
wrong += ['STILL ENGLISH ' + t for t in sorted(set(Seen(text).said) & set(Seen(english).said) - SAME)]
path = root + '/site/pl/index.html'
if '--check' in sys.argv:
    plain = lambda t: re.sub(r'<!--version-->[0-9.]*', '', t)
    if not os.path.exists(path) or plain(open(path, encoding='utf-8').read()) != plain(text):
        wrong.append('OLD: run res/site_pl.py')
elif not wrong:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'w', encoding='utf-8').write(text)
for w in wrong:
    print(w)
sys.exit(bool(wrong))
