# Bankomatix

Симулятор банкомата на C++17 с интерфейсом на Qt Widgets. Поддерживает вход по учебной карте, просмотр баланса, снятие и пополнение. Наличные учитываются по номиналам. Успешные операции сохраняются в текстовом журнале.

[Документация по коду на GitHub Pages](https://osipshmel.github.io/bankomatix/)

## Сборка

Для сборки нужны CMake 3.16 или новее, компилятор с поддержкой C++17 и Qt 6 Widgets. На macOS Qt Widgets входит в пакет Homebrew `qtbase`. Если CMake не находит Qt, передайте путь к установленному комплекту через `-DCMAKE_PREFIX_PATH=...`. CMake ищет установленный GoogleTest. Если пакет отсутствует, при первой настройке он скачает GoogleTest 1.17.0, проверит SHA-256 и соберёт его в каталоге сборки вместе с тестами.

### Release

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --config Release
cmake -E chdir build-release ctest -C Release --output-on-failure
./build-release/bankomatix
```

В Windows с генератором Visual Studio первые три команды те же. В PowerShell запустите `.\build-release\Release\bankomatix.exe`.

### Debug

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --config Debug
cmake -E chdir build-debug ctest -C Debug --output-on-failure
./build-debug/bankomatix
```

В Windows с генератором Visual Studio первые три команды те же. В PowerShell запустите `.\build-debug\Debug\bankomatix.exe`.

Флаг `-DBUILD_TESTING=OFF` отключает GoogleTest. Флаг `-DBUILD_ATM_UI=OFF` позволяет собрать библиотеки и их тесты без Qt.

## Документация по коду

Workflow `Publish Doxygen documentation` обновляет сайт после каждого пуша в `main`. Для первой публикации в настройках репозитория откройте **Settings → Pages** и выберите **GitHub Actions** в поле **Source**.

Установите Doxygen и убедитесь, что `doxygen` доступен через `PATH`. На macOS его можно установить командой `brew install doxygen`.

```sh
cmake -S . -B build-docs -DBUILD_DOCS=ON -DBUILD_ATM_UI=OFF -DBUILD_TESTING=OFF
cmake --build build-docs --target docs
```

Откройте `build-docs/docs/html/index.html`. В документации есть список классов, сигнатуры методов и ссылки на исходники.

## Данные при первом запуске

Приложение само создаёт `atm-initial.txt` в папке данных пользователя, если файла там ещё нет. По умолчанию оно берёт встроенные карты с ПИНами, начальные балансы и запас наличных. При обновлении со старой сборки оно переносит начальные данные из `atm-initial.txt` рядом с исполняемым файлом, если там есть копия.

В той же папке хранится `atm-journal.txt`. Банкомат создаёт журнал при первом успешном снятии или взносе. При следующих запусках он воспроизводит операции из журнала поверх начальных данных.

## Устройство

- `AtmService` выполняет команды. Конструктор принимает ссылку на `IStateStore`. Вызывающий код один раз проверяет PIN через `login` и передаёт возвращённый номер карты в следующие команды.
- `AtmState` держит балансы и кассу. `CashBreakdown` описывает количество по номиналам. `planWithdrawal` подбирает точную сумму ограниченной динамикой, сначала минимизируя количество монет, затем общее количество денежных знаков.
- `JournalStateStore` принимает пути к начальному файлу и журналу.
- `OperationRecord` содержит порядковый номер, вид операции, карту, сумму и номиналы. При открытии хранилище воспроизводит журнал поверх начального файла. При фиксации оно пишет полный журнал с новой строкой во временный файл и публикует его одной заменой. Расчёт на один пишущий процесс и восстановление после вылета процесса при работающей ОС.
- `AtmWindow` держит выбранную карту, введённую сумму и текущий экран. `main` передаёт окну `AtmService` для выполнения команд и хранилище для списка карт и остатков кассы.
- `AtmService::previewWithdrawal` подбирает номиналы перед подтверждением. Экран выдачи показывает фактические номиналы из сохранённой операции.
