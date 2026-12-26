# Idk

Idk — шахматный движок на современном C++20 с битовыми досками, magic
bitboards и поддержкой протокола UCI. Движок рассчитан на стандартные
шахматы и может использоваться с UCI-совместимыми оболочками, например
Arena, CuteChess и Lucas Chess.

## Возможности

- битовые доски и magic bitboards для ладей, слонов и ферзей;
- полная генерация легальных ходов: рокировка, en passant, превращение
  пешек, шах, мат и пат;
- Zobrist-хеши для транспозиций и троекратного повторения позиции;
- правило 50 ходов и ничью при недостаточном материале;
- negamax с alpha-beta, iterative deepening и quiescence search;
- MVV-LVA, killer moves, history heuristic и таблица транспозиций;
- материальная оценка с piece-square tables и интерполяцией между
  middlegame и endgame;
- асинхронный поиск, поэтому команды `stop`, `isready` и `quit`
  обрабатываются во время поиска.

## Требования

- компилятор с поддержкой C++20 (GCC, Clang или MSVC);
- CMake 3.16 или новее;
- стандартная библиотека потоков платформы.

## Сборка

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Release-сборка использует оптимизацию `-O3`. Исполняемый файл будет
`build/idk` (в Windows — `build/idk.exe`).

## Запуск и UCI

```sh
./build/idk
```

Пример сеанса:

```text
uci
isready
position startpos moves e2e4 e7e5
go depth 10
```

Поддерживаются команды:

- `uci`, `isready`, `ucinewgame`, `quit`;
- `setoption name Hash value <MB>` (по умолчанию 64 MB);
- `position startpos [moves ...]`;
- `position fen <FEN> [moves ...]`;
- `go depth <N>`, `go movetime <ms>`, `go nodes <N>`;
- `go wtime <ms> btime <ms> [winc <ms>] [binc <ms>] [movestogo <N>]`;
- `go searchmoves <ходы...>`, `go infinite`, `stop`.

Для отладки также доступны `perft <depth>`, `bench [depth]`, `d`, `fen`,
`eval` и `moves`.

## Тесты

```sh
ctest --test-dir build --output-on-failure
# или только перф-тесты:
./build/perft_test
```

Тестовый набор проверяет эталонные значения perft для стартовой позиции
(глубины 1–5), Kiwipete (глубины 1–4) и дополнительных стандартных позиций,
а также FEN, рокировку, en passant, мат/пат, ничьи, Zobrist-ключи и
поиск мата в один ход. Дополнительно есть короткая UCI smoke-проверка.

Для ручной проверки perft:

```text
position startpos
perft 4
```

## Структура

- `src/board.*` — позиция, ходы, make/unmake, FEN и Zobrist;
- `src/magic.*` — attack tables и magic bitboards;
- `src/search.*` — поиск, оценка узлов и transposition table;
- `src/eval.*` — материальная и позиционная оценка;
- `src/uci.*` — протокол UCI и фоновый поиск;
- `src/output.hpp` — потокобезопасный вывод UCI-строк;
- `tests/` — perft, правила и smoke-тесты.

Лицензия: MIT (см. `LICENSE`).
