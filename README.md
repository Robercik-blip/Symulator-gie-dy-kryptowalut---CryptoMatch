# Symulator giełdy kryptowalut - CryptoMatch
## Wieloparowy arkusz zleceń z opłatami transakcyjnymi

**CryptoMatch** to edukacyjny symulator dopasowywania zleceń na giełdzie kryptowalut. Program obsługuje kilka niezależnych par handlowych, priorytet ceny i czasu, zlecenia LIMIT i MARKET, anulowanie zleceń oraz prowizję od transakcji.

## Autorzy

- Robert Zhyvushka
- Petro Podufalyi

## Funkcje

- osobny arkusz zleceń dla każdej pary, domyślnie `BTC/USDT` i `ETH/USDT`;
- priorytet najlepszej ceny, a przy tej samej cenie kolejność FIFO;
- cena transakcji ustalana przez wcześniej oczekujące zlecenie (maker);
- obsługa zleceń LIMIT, MARKET i CANCEL;
- precyzja ceny do 2 miejsc i ilości kryptowaluty do 8 miejsc dziesiętnych;
- prowizja maker i taker: domyślnie 10 punktów bazowych (0,10%);
- wejście CSV i czytelne zdarzenia transakcji oraz statusy zleceń na wyjściu;
- testy bez zewnętrznych bibliotek i automatyczna kompilacja/testy dla Windows i Linux.

To symulacja edukacyjna: nie łączy się z giełdą, blockchainem ani prawdziwymi portfelami i nie składa rzeczywistych zleceń.

## Wymagania

- kompilator C++ obsługujący C++17;
- CMake 3.16 lub nowszy.

### Windows (PowerShell)

Wymagane są CMake oraz kompilator C++ (np. Visual Studio 2022 z komponentem „Desktop development with C++”).

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\cryptomatch.exe examples\orders.csv
```

### Linux

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/cryptomatch examples/orders.csv
```

## Format wejściowego CSV

Plik musi zawierać nagłówek:

```csv
type,id,pair,side,price,quantity
LIMIT,sell-1,BTC/USDT,SELL,41250.00,0.50000000
MARKET,buy-1,BTC/USDT,BUY,,0.20000000
CANCEL,sell-1,,,,
```

- `LIMIT` wymaga dodatniej ceny i ilości.
- `MARKET` wymaga pustego pola ceny; niewykonana reszta wygasa.
- `CANCEL` używa `id` anulowanego zlecenia; pozostałe pola muszą być puste.
- Obsługiwane pary to domyślnie `BTC/USDT` oraz `ETH/USDT`.
- Identyfikator zlecenia nie może być ponownie użyty, także po anulowaniu lub wykonaniu.
- Prowizja jest obliczana osobno dla maker i taker w jednostkach `USDT` z precyzją 8 miejsc.
- Nieprawidłowy rekord kończy działanie programu z numerem wiersza i komunikatem błędu.
- CSV używa prostych pól bez cudzysłowów; separator dziesiętny to kropka.

## Uruchomienie

Bez argumentu program czyta `examples/orders.csv`. Można podać własny plik:

```powershell
.\build\Release\cryptomatch.exe examples\orders.csv
.\build\Release\cryptomatch.exe --help
```

Wynik to CSV, z jednym nagłówkiem i zdarzeniami `TRADE`, `ORDER` lub `CANCEL`. Każda transakcja wypisuje parę, ID maker/taker, cenę, ilość i prowizje. Po niej program podaje wypełnioną i pozostałą ilość zlecenia. Statusy obejmują `FILLED`, `RESTING`, `PARTIALLY_FILLED_RESTING`, `EXPIRED` i `PARTIALLY_FILLED_EXPIRED`.
