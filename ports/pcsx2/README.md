# PCSX2 — основа ветки prebild

В этой ветке основой выбран **полный исходный код PCSX2**, а не лабораторный EE-интерпретатор. Полный PCSX2 подключён Git submodule `upstream/pcsx2` из официального репозитория:

- https://github.com/PCSX2/pcsx2
- Закреплённый commit: `c8081bf5d63b1b83b77112632e1113a25b81058c`.
- Лицензия: GPL-3.0-or-later; оригинальный текст и уведомления находятся в исходниках зависимости.
- `upstream.lock.json` фиксирует revision и SHA256 17 ключевых файлов. Проверка также требует чистого checkout всего исходного дерева.

**Подключение исходников не означает, что ядро перенесено на Vita. Рабочий PCSX2 VPK ещё не собран.** Ранее опубликованный `VITASX2-prebild-0.53.0.vpk` по-прежнему содержит LAB, а не полное ядро PCSX2.

## Получение исходников

```sh
git clone --recurse-submodules --branch codex/prebild-pcsx2-base https://github.com/HNKONE/VITASX2.git
cd VITASX2
# Для уже существующего checkout этой ветки:
git submodule update --init upstream/pcsx2
python3 tools/verify_pcsx2_base.py
```

Зависимость берётся без изменений. Её сборка ведётся отдельно, в своём `CMAKE_SOURCE_DIR`: обычный `add_subdirectory` не подходит для исходного PCSX2, который использует пути от собственного корня проекта.

## Выбор ядра

| `VITASX2_BACKEND` | Назначение | Статус |
|---|---|---|
| `PCSX2` — по умолчанию | Сборка всего исходного проекта PCSX2 | Источники подключены; необходимы зависимости desktop-сборки; перенос на Vita не реализован |
| `LAB` — только явно | Прежний EE Lab / prebild 0.53.0 | Регрессионная база, ограниченный эмулятор; не является полным PCSX2 |

При выборе `PCSX2` создаётся цель `pcsx2_backend`, которая вызывает CMake и сборку **настоящего upstream-проекта**. В ней нет автоматического переключения на LAB и нет выдачи старого VPK за порт PCSX2. Ошибочный backend и неподдержанный Vita target завершают настройку ошибкой.

## Сборка PCSX2 на компьютере

Установите зависимости по официальному [руководству PCSX2](https://pcsx2.net/docs/advanced/building/) и скрипту `.github/workflows/scripts/linux/build-dependencies-qt.sh` внутри `upstream/pcsx2`. На выбранной revision требуются, в частности, SDL3 3.2.6+, PNG 1.6.40+, FFmpeg 7.1+, а для desktop-интерфейса — Qt 6.10+. Это не зависимости старого LAB.

```sh
cmake -S . -B build-pcsx2 \
  -DVITASX2_BACKEND=PCSX2 \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DVITASX2_PCSX2_PREFIX_PATH=/absolute/path/to/deps
cmake --build build-pcsx2 --target pcsx2_backend --parallel 2
# После успешной desktop-сборки:
build-pcsx2/pcsx2/bin/pcsx2-qt
```

`VITASX2_PCSX2_QT=OFF` отключает desktop-интерфейс, а `VITASX2_PCSX2_TESTS=OFF` — тесты upstream. При отключённом интерфейсе не появляется готовое приложение для выбора BIOS/игры. Общие зависимости ядра всё равно нужны.

## Фактически проверенные препятствия для Vita

| Проверка | Результат | Источник |
|---|---|---|
| CMake upstream с VitaSDK | `Unsupported platform.` | `cmake/Pcsx2Utils.cmake`: у VitaSDK `CMAKE_SYSTEM_NAME=Generic` |
| Отдельная проверка архитектуры upstream | `Unsupported architecture: armv7-a` | `cmake/BuildParameters.cmake`: ветви x86-64 и ARM64, без ARMv7 |
| ABI VitaSDK | 4 байта на указатель | Реальная проверка компилятором ARM VitaSDK |
| Native configure в рабочей среде | Не найден PNG 1.6.40+ | Зависимости desktop-сборки не установлены; полного host executable нет |

Это результаты реальных вызовов CMake, а не вывод из числа тестов LAB. Логи находятся в `builds/pcsx2-base/`. Команда диагностики возвращает **2**, если есть блокирующие ошибки. Успешная проверка исходников и ожидаемое отклонение ARMv7 не считаются успешной сборкой порта.

```sh
python3 tools/probe_pcsx2_base.py \
  --output build-pcsx2-probes \
  --vitasdk /absolute/path/to/vitasdk
```

Отдельный architecture probe включает **неизменённый** `cmake/BuildParameters.cmake` PCSX2, чтобы показать второе препятствие за первой проверкой платформы. Он не подменяет Vita на ARM64 и не исправляет исходники upstream.

## Границы переноса

Сохраняем поведение полной системы PCSX2: EE/IOP, VU0/VU1, VIF/DMA/SIF, CDVD, SIO2/PAD, memory cards и SPU2. Менять требуется привязку к платформе и несовместимые с ARMv7 реализации. Удаление проверки архитектуры само по себе не переносит эти компоненты.

| Область | Исходники PCSX2 | Работа для Vita |
|---|---|---|
| Хост и жизненный цикл | `pcsx2/Host.h`, `VMManager.cpp`, `common/Threading*` | Vita filesystem, потоки, события, время, вывод ошибок, запуск/остановка VM |
| Память | `pcsx2/Memory.cpp`, `Memory.h`, `vtlb*`, `common` | Адаптация резервирования/отображения, обработчиков исключений и бюджета памяти |
| EE/IOP/VU | `Interpreter.cpp`, `R3000AInterpreter.cpp`, `VU0microInterp.cpp`, `VU1microInterp.cpp` | Сначала проверить полные интерпретаторы и 32-битную переносимость; ARMv7 JIT — отдельная работа |
| Векторные операции | `common/VectorIntrin.h`, `GS/GSVector*` | ARMv7/NEON либо корректные переносимые реализации; ARM64 нельзя включить для Vita флагом |
| Графика | `GS/Renderers/SW`, `GSDevice`, GS state/VRAM | Платформенный вывод Vita, порт зависимостей; программный renderer тоже требует аудита SIMD/JIT |
| Диск/контроллер/звук | `CDVD`, `SIO`, `SPU2` | Подключить существующие устройства к Vita I/O, кнопкам и аудио; не заменять их заглушками |

План проверки: полная desktop-база → платформенный слой Vita и интерпретаторы → настоящий BIOS → гостевые чтения ISO → игровое выполнение → производительность. Срок и достижимость игровой скорости на Vita этим изменением не установлены.

## Старый prebild

Старое приложение остаётся отдельным, Title ID `HNKVITAPB`; EE Lab 0.52.0 имеет `HNKVITA02`. Его можно воспроизвести явно:

```sh
cmake -S . -B build-lab -DVITASX2_BACKEND=LAB -DVITASX2_SANITIZERS=ON
cmake --build build-lab --parallel 2
ctest --test-dir build-lab --output-on-failure

cmake -S . -B build-vita-lab -DVITASX2_BACKEND=LAB \
  -DVITASX2_VITA=ON -DVITASX2_PREBILD=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita-lab --parallel 2
```

Все прежние VPK сохранены. В этой ветке не выпущен новый VPK с ярлыком PCSX2: сам PCSX2 на Vita ещё не собирается.
