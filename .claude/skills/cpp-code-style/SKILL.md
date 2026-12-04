---
name: "cpp-code-style"
description: "Пиши, ревьюй, рефактори и форматируй код на C++ (C++17/20/23) по современным практикам - RAII, const-correctness, умные указатели, C++ Core Guidelines, clang-format и clang-tidy. Используй для любых задач с .cpp/.hpp/.h/CMake и по запросам \"отформатируй C++ код\", \"code review плюсов\", \"приведи код в порядок\", \"современный C++\", \"настрой clang-format\". Также при добавлении или переносе моделей, DTO и эндпоинтов: они лежат в отдельных пакетах. В main.cpp только main, каждый класс лежит в своём файле. Write, review, refactor and format modern C++ following best practices."
---

# C++: хорошие практики и форматирование

Отвечай на языке пользователя. Идентификаторы в коде - по-английски, язык комментариев - как в проекте.

## Порядок работы

1. **Выясни конвенции проекта.** Поищи `.clang-format`, `.clang-tidy`, `.editorconfig`, `CMakeLists.txt` (стандарт языка), `CONTRIBUTING`. Если они есть - они главнее правил ниже. Не смешивай два стиля в одном файле.
2. **Стандарт.** Если не указан - C++20 (минимум C++17). Не используй возможности новее, чем поддерживает компилятор проекта (например, `std::format` требует GCC 13+/Clang 17+/MSVC 19.29+).
3. **Пиши или правь код** по разделам «Структура проекта», «Структура файлов», «Практики» и «Именование».
4. **Форматируй.** Есть `clang-format` - запусти его (`.clang-format` проекта или конфиг из раздела «Конфиги»). Нет - применяй правила из «Форматирования» вручную.
5. **Проверь.** Скомпилируй с предупреждениями; если есть `clang-tidy` и `compile_commands.json` - прогони его. Не применяй `clang-tidy -fix` ко всему проекту вслепую.
6. **Форматирование и смысл не смешивай.** Чисто стилевая правка не должна менять поведение. Если правишь и то и другое, в отчёте перечисли их отдельно.

В итоге коротко опиши, что изменено и почему. Находки уровня UB, утечек, гонок данных вынеси отдельно и наверх.

## Форматирование

Источник истины - `.clang-format`. Кратко, что он задаёт:

- Отступ 4 пробела, без табуляций. Строка до 100 символов.
- Скобки в стиле Attach: `if (x) {`. Фигурные скобки у `if/for/while` всегда, даже для одной строки.
- `*` и `&` прижаты к типу: `int* p`, `const std::string& s`. Одна декларация на строку.
- Содержимое namespace без отступа; закрытие с комментарием: `}  // namespace app`.
- Модификаторы доступа на уровне `class`. Порядок секций: `public`, `protected`, `private`; внутри - типы, конструкторы и деструктор, методы, данные.
- Если параметры не помещаются в строку, переноси их после `(`; если и тогда не влезают - по одному на строку.
- Пробел после `if/for/while/switch`, вокруг бинарных операторов и после запятой; без пробела перед `(` в вызове функции. Два пробела перед `//` в конце строки.
- `#pragma once` вместо include guard'ов.
- `#include` в группах через пустую строку: связанный заголовок (для `foo.cpp` это `foo.hpp`) → стандартная библиотека → сторонние и C-заголовки → заголовки проекта. Внутри группы по алфавиту.

Эталонный пример (`clang-format` его не меняет):

```cpp
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace app {

/// Хранилище пар «ключ - значение» с ограниченной ёмкостью.
class Registry {
public:
    explicit Registry(std::size_t capacity) : capacity_(capacity) {}

    /// Добавляет или обновляет запись. Возвращает false, если место закончилось.
    [[nodiscard]] bool add(std::string_view key, int value);
    [[nodiscard]] std::optional<int> find(std::string_view key) const;
    [[nodiscard]] std::size_t size() const noexcept { return items_.size(); }

private:
    struct Item {
        std::string key;
        int value;
    };

    std::size_t capacity_;
    std::vector<Item> items_;
};

}  // namespace app
```

## Именование

| Сущность | Стиль | Пример |
|---|---|---|
| Типы: class, struct, enum, using, concept | PascalCase | `HttpClient` |
| Функции, методы, переменные, параметры | snake_case | `parse_header`, `item_count` |
| Приватные и protected поля | snake_case_ | `capacity_` |
| Поля простой структуры без инварианта | snake_case | `key` |
| constexpr и глобальные константы | kPascalCase | `kMaxItems` |
| Значения enum class | PascalCase | `Color::DarkRed` |
| Параметры шаблонов | PascalCase | `typename Value` |
| Пространства имён | lowercase | `app::detail` |
| Макросы (по возможности не использовать) | UPPER_SNAKE с префиксом | `APP_ASSERT` |
| Файлы | snake_case | `http_client.cpp` |

Имена должны быть произносимыми и говорящими. Булевы читаются как утверждение: `is_empty()`, `has_value`. Единицы измерения - в имени или в типе (`timeout_ms`, лучше `std::chrono::milliseconds`).

## Структура проекта: пакеты

Модели, DTO и эндпоинты лежат каждые в своём пакете. В C++ пакет - это каталог под `src/` и одноимённый вложенный namespace: `src/dto/review.hpp` объявляет `app::dto::ReviewRequest`. Путь в `#include` читается как импорт пакета: `#include "dto/review.hpp"`. Заголовки прямо в `src/` относятся к корневому namespace.

| Пакет | Что лежит | Чего там нет |
|---|---|---|
| `models/` | Доменные типы и настройки: данные с инвариантами и смыслом (`Identity`, `Config`) | JSON и HTTP, обращений к `dto/`, `endpoints/`, `services/` |
| `dto/` | Объекты передачи данных на границе: тела запросов и ответов, их разбор и сборка (`from_json`, `to_json`) | Бизнес-логики, вызовов сервисов, обращений к `endpoints/` |
| `endpoints/` | Обработчики входящих запросов (маршрут, RPC-метод): разбирают вход в DTO, зовут сервисы, отдают DTO | Определений моделей и DTO, транспорта (сокеты, Beast) |

- Один файл - один пакет. DTO не объявляют в `.cpp` эндпоинта, модель - в заголовке DTO. Не сваливай их в общие `core`, `common`, `utils`.
- Зависимости идут в одну сторону: `endpoints` → `dto` → `models`. Модель ничего не знает о `dto` и `endpoints`, DTO - об `endpoints`.
- Остальной код тоже раскладывай по пакетам: бизнес-логика и клиенты внешних API - в `services/`, транспорт (сокеты, HTTP-сервер) - в `server/`. Эндпоинты зовут сервисы, а модели, DTO, сервисы и эндпоинты о транспорте не знают: `server/` вызывает эндпоинты, а не наоборот.
- Из модели в DTO и обратно данные переносит эндпоинт или функция в `dto/`, но не сама модель.
- Имена: DTO-сообщения оканчиваются на `Request`, `Response` или `Result`, а вложенные части называют по смыслу (`ServerInfo`). Файл эндпоинта - `<имя>_endpoint.{hpp,cpp}`, файл DTO - по теме (`review.hpp`).
- Новый пакет - это каталог, namespace и строки в `CMakeLists.txt`.
- Направление зависимостей проверяют четыре команды, они ничего не должны печатать:

```bash
grep -rnE '#include "(dto|endpoints|services|server)/' src/models
grep -rnE '#include "(endpoints|services|server)/' src/dto
grep -rnE '#include "(dto|endpoints|server)/' src/services
grep -rnE '#include "server/' src/endpoints
```

## Структура файлов

- В `main.cpp` только функция `main` (и `#include`). Константы, вспомогательные функции, классы и обработчики лежат в своих файлах, а `main` собирает объекты и запускает работу.
- Каждый класс - в своём файле. Классом здесь считаются и `class`, и `struct`: `<имя_в_snake_case>.hpp` с объявлением и `<имя>.cpp` с определениями, если они есть (`HttpResponse` - `http_response.hpp`). Два типа в одном файле - повод разнести, даже если оба маленькие.
- Правило не касается типов внутри функции (строка таблицы в тесте, локальный RAII-guard), вложенных типов, свободных функций, констант и `using`. Не делят сторонний и вендорный код и файлы, которые по замыслу цельные (например, однофайловый `mini_test.hpp`).
- Свободные функции одной темы можно держать вместе (`jsonrpc.hpp`).
- Проверка, команды приблизительные. Первая должна напечатать только `int main() {`, остальные - ничего (вендорные и цельные по замыслу файлы в их выдаче - исключение). Вторая ищет файлы с несколькими классами, третья - классы, которые лежат не в «своём» файле, в том числе единственные (например, вспомогательный `Bench` в `verify_test.cpp`):

```bash
grep -nE '^[^ #}/]' src/main.cpp
grep -cE '^(class|struct) [A-Za-z0-9_]+[^;]*$' $(find src tests -name '*.hpp' -o -name '*.cpp') | awk -F: '$2 > 1'
for f in $(find src tests -name '*.hpp' -o -name '*.cpp'); do
  grep -hE '^(class|struct) [A-Za-z0-9_]+[^;]*$' "$f" | sed -E 's/^(class|struct) ([A-Za-z0-9_]+).*/\2/' | while read -r c; do
    s=$(echo "$c" | sed -E 's/([a-z0-9])([A-Z])/\1_\2/g' | tr 'A-Z' 'a-z')
    case "$(basename "$f")" in "$s".hpp|"$s".cpp) ;; *) echo "$f: $c" ;; esac
  done
done
```

## Практики

### Ресурсы и владение
- RAII для всего: память, файлы, сокеты, мьютексы. Без голых `new/delete`, `malloc/free` и ручных `lock/unlock`.
- По умолчанию `std::unique_ptr` + `std::make_unique`. `shared_ptr` только при настоящем разделяемом владении, `weak_ptr` - чтобы разорвать циклы.
- Сырой указатель, ссылка, `std::span`, `std::string_view` не владеют. Не возвращай и не храни их дольше, чем живёт источник; не бери `string_view` от временной строки.
- Правило нуля: пусть компилятор сам генерирует special members. Нужен один из пяти - определи, `= default` или `= delete` все пять. Move-операции и `swap` - `noexcept`.
- Конструктор устанавливает инвариант - полуинициализированных объектов не бывает. Список инициализации пиши в порядке объявления полей.

### Типы и const
- `const` по умолчанию: переменные, ссылки, методы. `constexpr`/`consteval`, где вычисление возможно на этапе компиляции.
- `auto`, когда тип очевиден справа (`make_unique`, итераторы, лямбды); явный тип, когда он несёт смысл. В range-for - `const auto&` или `auto&`.
- `enum class` вместо `enum`, `using` вместо `typedef`, `nullptr` вместо `NULL`/`0`.
- Только `static_cast` и другие именованные приведения; C-style cast не использовать. `reinterpret_cast` и `const_cast` - редко, изолированно, с комментарием.
- Не смешивай знаковые и беззнаковые. `std::size_t` для размеров, типы фиксированной ширины (`std::int32_t`) - когда важна разрядность.
- `std::optional` - «значения может не быть», `std::variant` - один из нескольких типов, `std::expected` (C++23) или коды ошибок - ожидаемые сбои.
- Фигурная инициализация защищает от сужения, но помни ловушку `std::vector<int>{3, 0}` против `std::vector<int>(3, 0)`.

### Функции
- Короткие и с одной задачей (ориентир - до 40 строк, до 4-5 параметров; больше - выдели структуру). Ранний возврат вместо глубокой вложенности.
- Параметры: дешёвые типы - по значению, дорогие для чтения - `const T&`, строки только для чтения - `std::string_view`, последовательности - `std::span`, «забираю себе» - по значению и `std::move`.
- Out-параметров нет: возвращай значение, структуру или `std::pair`/`std::tuple` и разбирай через structured bindings.
- `[[nodiscard]]` для функций, чей результат нельзя игнорировать; `noexcept` для заведомо не бросающих.
- Лямбды: явные захваты вместо `[=]` и `[&]`, если лямбда живёт дольше текущей области; `this` не захватывай неявно.
- Внутренние функции в `.cpp` - в анонимном namespace или `static`.

### Классы
- `struct` - данные без инварианта, `class` - с инвариантом; данные приватные.
- `explicit` для одноаргументных конструкторов и операторов преобразования. `override` или `final` для виртуальных методов.
- Полиморфная база: виртуальный публичный деструктор или защищённый невиртуальный. Не вызывай виртуальные функции из конструктора и деструктора.
- Композиция предпочтительнее наследования. Интерфейс - чисто абстрактный класс без данных.
- Сравнения: `auto operator<=>(const T&) const = default;` (C++20).

### Ошибки
- Исключения - для исключительных ситуаций, не для управления потоком. Лови по `const&`, не бросай из деструкторов.
- Предусловия внутри кода проверяй через `assert`; входные данные публичного API проверяй всегда.
- Не глотай ошибки молча. Если проект собран с `-fno-exceptions`, следуй его модели ошибок.

### Шаблоны и стандартная библиотека
- Концепты и `requires` вместо SFINAE и `enable_if`; `if constexpr` вместо перегрузок по тегам.
- Алгоритмы и `std::ranges` вместо ручных циклов, когда читается лучше; иначе обычный range-for.
- `std::vector` по умолчанию, `std::array` вместо C-массивов, `reserve`, когда размер известен, `emplace_back` для конструирования на месте.
- `std::string`, `std::format` (C++20) и `std::print` (C++23) вместо `char*`, `printf`, `sprintf`. `std::chrono` для времени, `std::filesystem` для путей.
- В вывод - `'\n'`, а не `std::endl` (он ещё и сбрасывает буфер).

### Конкурентность
- `std::jthread` вместо `std::thread`, `std::scoped_lock` вместо ручных блокировок. Общие данные - либо под мьютексом, либо неизменяемые.
- Под мьютексом не вызывай чужой код и не жди. `std::atomic` - только если понимаешь модель памяти; `volatile` для синхронизации не годится.
- Многопоточный код прогоняй под ThreadSanitizer.

### Производительность
- Сначала корректность и читаемость, оптимизация - по результатам профилирования. Но лишних копий не делай: передача по ссылке, `std::move`, `reserve`, `string_view`.
- Следи за стоимостью `shared_ptr` (атомарные счётчики) и за виртуальными вызовами в горячих циклах.

### Чего избегать
`using namespace` в заголовках, макросы вместо `constexpr`/`inline`/шаблонов, изменяемые глобальные переменные, `goto`, C-style cast, `const_cast` для обхода константности, ссылки и указатели на локальные объекты после выхода из функции, неинициализированные переменные, магические числа (давай имя через `constexpr`), `std::auto_ptr`, `std::bind` (есть лямбды), закомментированный код.

## Комментарии

Код отвечает на вопрос «что», комментарий - «почему» и контракт: предусловия, владение, потокобезопасность, исключения. Публичный API документируй через `///` (Doxygen). `TODO` пиши с контекстом: `// TODO(name): причина`. Комментарий, пересказывающий код, лучше удалить.

## Чеклист ревью

Иди сверху вниз - от серьёзного к косметике:

1. **Корректность:** UB, выход за границы, висячие ссылки, неинициализированные данные, переполнение, гонки.
2. **Ресурсы и владение:** утечки, двойное освобождение, кто владеет объектом, исключение-безопасность.
3. **Ошибки:** игнорируемые результаты, проглоченные исключения, непроверенный ввод.
4. **API:** `const`, `explicit`, `[[nodiscard]]`, `noexcept`, передача параметров, минимальная видимость.
5. **Структура:** модели, DTO и эндпоинты лежат в своих пакетах, зависимости идут `endpoints` → `dto` → `models` (четыре `grep` из раздела «Структура проекта» пусты); в `main.cpp` только `main`, каждый класс в своём файле (обе проверки из раздела «Структура файлов» чистые).
6. **Читаемость:** имена, длина функций, вложенность, комментарии «почему».
7. **Форматирование:** `clang-format --dry-run --Werror` проходит.

Каждое замечание сопровождай причиной и конкретным исправлением.

## Инструменты

```bash
clang-format -i --style=file src/*.cpp include/*.hpp        # отформатировать
clang-format --dry-run --Werror --style=file <файл>         # проверка для CI
clang-tidy -p build <файл.cpp>                              # нужен build/compile_commands.json
```

- Предупреждения компилятора: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual`.
- Санитайзеры в отладочной сборке: `-fsanitize=address,undefined`, отдельно `-fsanitize=thread`.
- CMake: `CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_STANDARD_REQUIRED ON`, `CMAKE_CXX_EXTENSIONS OFF`, `CMAKE_EXPORT_COMPILE_COMMANDS ON`.
- Нет `clang-format` в окружении - можно поставить `pip install clang-format clang-tidy`.

## Конфиги

Если в проекте нет своих и пользователь просит настроить форматирование - положи в корень репозитория. Проверены на clang-format 23 и clang-tidy 23; `InsertBraces` требует clang-format 15+.

`.clang-format`:

```yaml
---
Language: Cpp
BasedOnStyle: Google
Standard: c++20
IndentWidth: 4
ContinuationIndentWidth: 4
AccessModifierOffset: -4
ColumnLimit: 100
NamespaceIndentation: None
FixNamespaceComments: true
PointerAlignment: Left
DerivePointerAlignment: false
BreakBeforeBraces: Attach
InsertBraces: true
AllowShortFunctionsOnASingleLine: Inline
AllowShortIfStatementsOnASingleLine: Never
AllowShortLoopsOnASingleLine: false
AllowShortCaseLabelsOnASingleLine: false
BinPackArguments: false
BinPackParameters: false
AlignAfterOpenBracket: AlwaysBreak
IndentCaseLabels: true
SpaceBeforeParens: ControlStatements
SortIncludes: CaseSensitive
IncludeBlocks: Regroup
IncludeCategories:
  - Regex: '^<[^./]+>$'   # стандартная библиотека C++: <vector>
    Priority: 2
  - Regex: '^<.*>$'       # C-заголовки и сторонние библиотеки
    Priority: 3
  - Regex: '^".*"$'       # заголовки проекта
    Priority: 4
...
```

`.clang-tidy`:

```yaml
---
Checks: >
  -*,
  bugprone-*,
  clang-analyzer-*,
  cppcoreguidelines-*,
  misc-*,
  modernize-*,
  performance-*,
  portability-*,
  readability-*,
  -cppcoreguidelines-avoid-magic-numbers,
  -cppcoreguidelines-owning-memory,
  -cppcoreguidelines-pro-bounds-pointer-arithmetic,
  -misc-include-cleaner,
  -misc-non-private-member-variables-in-classes,
  -modernize-use-trailing-return-type,
  -portability-avoid-pragma-once,
  -readability-identifier-length,
  -readability-magic-numbers
WarningsAsErrors: ''
HeaderFilterRegex: '^(include|src)/'
CheckOptions:
  - { key: readability-identifier-naming.NamespaceCase,         value: lower_case }
  - { key: readability-identifier-naming.ClassCase,             value: CamelCase }
  - { key: readability-identifier-naming.StructCase,            value: CamelCase }
  - { key: readability-identifier-naming.EnumCase,              value: CamelCase }
  - { key: readability-identifier-naming.EnumConstantCase,      value: CamelCase }
  - { key: readability-identifier-naming.TemplateParameterCase, value: CamelCase }
  - { key: readability-identifier-naming.FunctionCase,          value: lower_case }
  - { key: readability-identifier-naming.VariableCase,          value: lower_case }
  - { key: readability-identifier-naming.ParameterCase,         value: lower_case }
  - { key: readability-identifier-naming.PrivateMemberCase,     value: lower_case }
  - { key: readability-identifier-naming.PrivateMemberSuffix,   value: _ }
  - { key: readability-identifier-naming.ProtectedMemberCase,   value: lower_case }
  - { key: readability-identifier-naming.ProtectedMemberSuffix, value: _ }
  - { key: readability-identifier-naming.ConstexprVariableCase, value: CamelCase }
  - { key: readability-identifier-naming.ConstexprVariablePrefix, value: k }
  - { key: readability-identifier-naming.GlobalConstantCase,    value: CamelCase }
  - { key: readability-identifier-naming.GlobalConstantPrefix,  value: k }
  - { key: readability-identifier-naming.MacroDefinitionCase,   value: UPPER_CASE }
  - { key: readability-function-cognitive-complexity.Threshold, value: 20 }
...
```