# Pasijans

Klondike pasijans za Windows u jednoj izvršnoj datoteci, bez instalacije i dodatnih datoteka.
Napisan u C++17 (Win32 + GDI+). Sve su karte nacrtane kodom.

## Mogućnosti

- četiri špila: klasični, moderni (velike oznake), četverobojni i noćni
- četiri pozadine: tamnozelena, tamnoplava, bordo i antracit
- desni klik šalje kartu ili niz na najvjerojatnije mjesto
- okretanje 1 ili 3 karte, poništavanje poteza, ponavljanje iste podjele
- vrijeme, broj poteza i statistika

## Upravljanje

| Unos | Radnja |
| --- | --- |
| Desni klik ili dvoklik na kartu | Šalje kartu na temelj ili odgovarajući stupac |
| Desni klik na pozadinu, `A` | Šalje na temelje sve što može |
| Povlačenje lijevom tipkom | Ručno premještanje |
| Klik na špil, razmaknica | Okreće nove karte |
| `Ctrl+Z` | Poništava potez |
| `F2` | Nova igra |
| `1`–`4` | Odabir špila |
| `B` | Sljedeća pozadina |
| `F1` | Pomoć |

## Prevođenje

Potreban je MinGW-w64 (g++ i windres).

**Linux (Debian/Ubuntu):**

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh build.sh
```

**Windows:** u ljusci MSYS2 UCRT64 ili MINGW64, s instaliranim paketom gcc za tu ljusku:

```sh
windres app.rc -O coff -o app.o
g++ -std=c++17 -O3 -Wall -municode -mwindows -static -s pasijans.cpp app.o -o Pasijans.exe -lgdiplus -lgdi32 -luser32 -ladvapi32
```

S dodatnom zastavicom `-DTEST`, pokretanje s argumentom `/test` provjerava pravila na 6000 partija
i zapisuje rezultat u `test.txt`.

## Postavke

Postavke i statistika nalaze se u registru, u `HKEY_CURRENT_USER\Software\Pasijans`.

## Licenca

[MIT](LICENSE): svatko smije slobodno preuzeti, koristiti, mijenjati i dijeliti ovaj kod, uz zadržavanje obavijesti o autorskom pravu i tekst licence.
