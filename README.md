# CresizerSynth

[![CI](https://github.com/fairchecker/CresizerSynth/actions/workflows/ci.yml/badge.svg)](https://github.com/fairchecker/CresizerSynth/actions/workflows/ci.yml)

**CresizerSynth** — учебный VSTi-синтезатор на C++ с использованием [JUCE](https://github.com/juce-framework/JUCE).

Проект разрабатывается как командный проект с разделением на **DSP/backend**, **GUI/JUCE** и **integration/testing**.

---

## Project structure

Проект разделён на три основных слоя:

```text
                         ┌──────────────────────┐
                         │       JUCE / UI      │
                         │      GUI layer       │
                         └──────────┬───────────┘
                                    │
                              parameters
                                    │
                         ┌──────────▼───────────┐
                         │     Integration      │
                         │ parameter/state sync │
                         │      audio bridge    │
                         └──────────┬───────────┘
                                    │
                         ┌──────────▼───────────┐
                         │      DSP / Core      │
                         │  synthesis & maths   │
                         │  audio processing    │
                         └──────────────────────┘
```

### Core / DSP

Отвечает за непосредственно синтез и обработку аудиосигнала:

* осцилляторы;
* генерацию waveform;
* envelope;
* фильтры;
* эффекты;
* математические функции;
* обработку аудиобуфера;
* внутренние DSP-компоненты.

Этот слой по возможности не должен зависеть от JUCE GUI.

### JUCE / GUI

Отвечает за взаимодействие с пользователем и интеграцию с JUCE:

* интерфейс плагина;
* knobs/sliders/buttons;
* визуальное оформление;
* `AudioProcessor`;
* `AudioProcessorEditor`;
* взаимодействие с host;
* MIDI/audio input/output;
* JUCE-specific code.

### Integration / Testing

Отвечает за соединение DSP и GUI:

* передача параметров между интерфейсом и DSP;
* синхронизация состояния;
* связывание UI-контролов с параметрами;
* проверка корректности взаимодействия компонентов;
* integration tests;
* поиск и воспроизведение багов;
* проверка сборки и поведения плагина.

---

# Team

| Участник        | Основная зона ответственности                          |
| --------------- | ------------------------------------------------------ |
| **fairchecker** | Backend, DSP, основная математика, базовый фреймворк   |
| **okeshiiish**    | Frontend, GUI, JUCE и взаимодействие с JUCE API        |
| **shugarm**     | Integration, соединение frontend/backend, тестирование |

### fairchecker — Backend / DSP

Отвечает за:

* архитектуру core/DSP части;
* основные математические алгоритмы;
* генерацию и обработку аудиосигнала;
* DSP-компоненты;
* базовые интерфейсы между DSP и остальными частями проекта;
* общую backend-архитектуру.

### okeshiiish — Frontend / JUCE

Отвечает за:

* GUI;
* визуальный дизайн;
* компоненты интерфейса;
* работу с `AudioProcessorEditor`;
* JUCE-specific implementation;
* взаимодействие интерфейса с параметрами плагина;
* пользовательское взаимодействие.

### shugarm — Integration / QA

Отвечает за:

* связывание GUI и DSP;
* parameter/state communication;
* integration layer;
* тестирование отдельных компонентов;
* integration testing;
* проверку поведения плагина;
* регрессионное тестирование;
* поиск и фиксацию багов.

---

# Architecture principles

Чтобы проект не превратился в один большой JUCE-класс, придерживаемся нескольких принципов.

### 1. DSP не зависит от GUI

DSP-компоненты должны по возможности работать независимо от интерфейса.

```text
GUI
 │
 ▼
Parameters
 │
 ▼
DSP
 │
 ▼
Audio
```

GUI не должен напрямую управлять внутренними состояниями DSP-компонентов.

### 2. JUCE-specific code изолируется

Код, необходимый исключительно для работы с JUCE, желательно держать на границе системы.

Это позволяет:

* проще тестировать DSP;
* уменьшить связанность;
* менять UI без переписывания DSP;
* лучше понимать архитектуру проекта.

### 3. Parameters — единый источник состояния

Каждый пользовательский параметр должен иметь определённое представление в integration layer.

Например:

```text
Oscillator
├── waveform
├── frequency
└── amplitude

Filter
├── cutoff
├── resonance
└── type

Envelope
├── attack
├── decay
├── sustain
└── release
```

UI изменяет параметр → integration layer передаёт его DSP → DSP использует актуальное значение.

### 4. Компоненты должны быть максимально независимыми

Предпочтительно:

```text
Oscillator
Filter
Envelope
Effect
    ↓
Synthesizer
    ↓
AudioProcessor
```

а не:

```text
AudioProcessor
 ├── oscillator code
 ├── filter code
 ├── envelope code
 ├── UI logic
 ├── parameter logic
 └── everything else
```

---

# Suggested directory structure

По мере роста проекта структуру можно привести примерно к следующему виду:

```text
CresizerSynth/
│
├── include/
│   ├── core/
│   │   ├── Oscillator.h
│   │   ├── Filter.h
│   │   ├── Envelope.h
│   │   └── Synthesizer.h
│   │
│   ├── integration/
│   │   └── Parameters.h
│   │
│   └── ui/
│       ├── MainComponent.h
│       ├── Knob.h
│       └── ...
│
├── src/
│   ├── core/
│   │   ├── Oscillator.cpp
│   │   ├── Filter.cpp
│   │   ├── Envelope.cpp
│   │   └── Synthesizer.cpp
│   │
│   ├── integration/
│   │   ├── Parameters.cpp
│   │   └── ...
│   │
│   ├── PluginProcessor.cpp
│   ├── PluginProcessor.h
│   ├── PluginEditor.cpp
│   └── PluginEditor.h
│
├── tests/
│   ├── core/
│   └── integration/
│
├── JUCE/
├── CMakeLists.txt
└── README.md
```

Это **целевая структура**, а не требование реализовать всё сразу.

---

# Roadmap

## Phase 0 — Project foundation

**Цель:** получить стабильный минимальный проект, который собирается у всех участников.

* [x] Создать репозиторий
* [x] Подключить JUCE
* [x] Настроить CMake
* [x] Зафиксировать используемую версию JUCE
* [x] Проверить сборку на всех рабочих окружениях (CI-матрица Ubuntu / macOS / Windows; run 48176308304 — все job'ы зелёные)
* [x] Определить базовую архитектуру
* [x] Определить правила взаимодействия между слоями

---

## Phase 1 — DSP foundation

**Цель:** получить минимальный работающий звуковой движок без сложного GUI.

* [x] Базовый audio processing pipeline
* [x] Oscillator
* [x] Основные waveform (Sine / Saw / Square / Triangle + anti-alias)
* [x] Frequency / amplitude control
* [x] Envelope
* [x] Базовый filter
* [x] Стабильная обработка audio buffer
* [x] Проверка DSP-компонентов независимо от GUI

**Результат:**

```text
MIDI / parameters
        ↓
   Synthesizer
        ↓
      Audio
```

---

## Phase 2 — Parameter system

**Цель:** определить единый способ управления состоянием синтезатора.

* [x] Описать все основные параметры
* [x] Определить диапазоны параметров (gain -120..0 dB)
* [x] Нормализация параметров
* [x] Parameter → DSP communication (ParameterBridge)
* [x] Parameter → GUI communication (APVTS attachments)
* [x] Синхронизация GUI и внутреннего состояния
* [x] Подготовить систему сохранения состояния (APVTS save/load)

---

## Phase 3 — GUI

**Цель:** создать полноценный интерфейс синтезатора.

* [x] Основной layout
* [x] Oscillator controls
* [x] Envelope controls
* [x] Filter controls
* [x] Master controls
* [x] Knobs/sliders
* [x] Value display
* [x] Visual feedback
* [x] Обработка пользовательского ввода
* [x] Привязка UI к parameter system
* [x] Визуальное отображение клавиш пианино снизу

![UI фазы 3: осциллятор, ADSR, мастер-гейн, фильтр и клавиатура](docs/ui-phase3.png)

### Проверки фазы 3

Сценарии ниже закрыты автоматическими тестами и host-валидацией; отдельная слуховая приёмка не выполнялась.

* [x] Щелчки гейна — `testParameterAutomationIsClickFree` (Δ ≤ 0.006) и pluginval Editor Automation
* [x] Сохранение пресета в хосте — `testFullStateRoundTrip` (все 10 параметров) и pluginval Plugin state restoration
* [x] Автоматизация — `testParameterAutomationIsClickFree` и pluginval Automation (44.1/48/96 кГц × блоки 64…1024) + Editor Automation
* [x] Инструментальная проверка — отсутствие аллокаций в `processBlock` (`testNoAllocationInProcessBlock`: 0)
* [x] Чистота выхода — отсутствие грязи/клиппинга на аккордах (проверено владельцем после переноса клиппера за мастер-гейн)
* [x] Щелчки — retrigger/steal исправлены (`testNoClickOnRetriggerOrSteal`: steady 0.006, retrigger 0.003, steal 0.005)

---

## Phase 4 — Integration

**Цель:** полностью связать интерфейс, параметры и DSP.

```text
┌──────────┐
│    GUI   │
└────┬─────┘
     │
     ▼
┌──────────────┐
│  Parameters  │
└──────┬───────┘
       │
       ▼
┌──────────────┐
│     DSP      │
└──────┬───────┘
       │
       ▼
    Audio
```

* [x] GUI → parameters (APVTS accessor public for future GUI)
* [x] Parameters → DSP (ParameterBridge reads cached atomics)
* [x] MIDI → synthesizer (`testHostMidiRouting`: sample offsets, note-off/all-sound-off; QWERTY в `testKeyboardStateThroughProcessor`)
* [x] QWERTY-клавиатура в редакторе (`MidiKeyboardComponent`, база C4)
* [x] Audio → host (`testAudioOutputContract`: очистка буфера, mono/stereo, нулевые блоки, потолок 0.95)
* [x] Проверка automation (`testParameterAutomationIsClickFree`: gain/filter/ADSR без скачков; sustain сглаживается на звучащей ноте в `testEnvelopeSustainAutomation`, хвост release не обрезается; pluginval Automation + Editor Automation)
* [x] Проверка state save/load в хосте (`testFullStateRoundTrip`: все 10 параметров, повреждённые данные; pluginval Plugin state restoration; Ardour session `master.gain=-24` восстановлен после reopen)
* [x] Устранение race conditions и проблем синхронизации (аудит владения потоками, `testConcurrentParameterAndKeyboardAccess`; ThreadSanitizer — 0 предупреждений; pluginval Parameter thread safety / Background thread state; keyboard-state lock пропускается на тихих блоках)
* [x] Проверка поведения в реальном host (Ardour 8.12.0, Linux: VST3 загружен, MIDI→audio render 5 s, state save/reopen; см. `tasks/daw-validation.md`; pluginval v1.0.4 strictness 10, включая Editor и Editor Automation)

---

## Phase 5 — Effects & advanced DSP

**Цель:** расширить звуковые возможности синтезатора.

Первый набор реализован локально и ожидает ревью. [Параметры, порядок обработки и результаты тестов](tasks/phase5-dsp.md) · [Задачи для shugarm](tasks/shugarm-phase5.md).

* [x] LFO — синусоидальное тремоло
* [ ] Additional oscillators
* [x] Multiple filter modes — Lowpass, Highpass, Bandpass, Notch
* [x] Distortion — tanh с управлением Drive и Mix
* [x] Delay — время, обратная связь и Mix
* [ ] Reverb
* [ ] Chorus
* [ ] Additional modulation
* [x] Polyphony (fixed-size, oldest voice stealing)
* [ ] Unison
* [ ] Portamento

---

## Phase 6 — Testing

**Цель:** убедиться, что изменение одного компонента не ломает остальные.

### Unit tests

Проверять отдельно:

* oscillator;
* envelope;
* filters;
* parameter mapping;
* utility functions;
* DSP mathematical functions.

### Integration tests

Проверять:

* GUI → parameter;
* parameter → DSP;
* MIDI → synthesizer;
* DSP → audio output;
* state save/load;
* plugin initialization.

### Manual testing

Проверять плагин в реальном DAW:

* загрузка;
* MIDI input;
* automation;
* preset/state handling;
* стабильность;
* отсутствие audible artifacts;
* корректность UI.

---

## Phase 7 — Polish & release

**Цель:** превратить рабочий прототип в законченную версию.

* [ ] Оптимизация DSP
* [ ] Проверка CPU usage
* [ ] Проверка memory usage
* [ ] Обработка edge cases
* [ ] Финальный UI polish
* [ ] Устранение известных багов
* [ ] Документация
* [ ] Release build
* [ ] Проверка на поддерживаемых платформах
* [ ] Создание первого релиза

---

# Development workflow

Для работы над проектом используем небольшие независимые задачи.

Пример:

```text
Issue
  ↓
Implementation
  ↓
Local testing
  ↓
Pull Request
  ↓
Code review
  ↓
Integration
  ↓
Test
```

### Branches

Рекомендуемый формат:

```text
main
├── feature/dsp-oscillator
├── feature/gui-filter
├── feature/parameter-system
├── fix/filter-crash
└── test/oscillator
```

### Commit messages

Желательно использовать понятные сообщения:

```text
feat: add oscillator
feat: add filter controls
fix: prevent invalid parameter range
test: add oscillator tests
refactor: separate DSP from JUCE
ui: redesign envelope section
build: update CMake configuration
```

---

# Definition of Done

Задача считается завершённой, если:

* код собирается;
* новая функциональность работает;
* существующая функциональность не сломана;
* соответствующие тесты добавлены или обновлены;
* integration layer корректно соединяет компоненты;
* код находится в соответствующем архитектурном слое;
* Pull Request прошёл review.

---

# Current status

> **Project stage** — Phase 5 in progress. First DSP changes ready for review.

End-to-end pipeline работает и проверен автоматически:

```text
MIDI
 ↓
JUCE
 ↓
Parameters
 ↓
DSP
 ↓
Audio
 ↓
Host
```

Проверки фаз 0–4:

* `ctest` — 48 test functions in one executable plus 9 per-case regression tests, Release; ThreadSanitizer CI job — 0 warnings.
* Ardour 8.12.0 (Linux): VST3 загружен, MIDI-driven 5 s render, состояние `master.gain=-24` восстановлено после reopen (`tasks/daw-validation.md`).
* pluginval v1.0.4, strictness 10, VST3 (Linux): `SUCCESS` (state, automation, editor, parameter thread safety).
* GitHub Actions run 48176308304: Ubuntu / macOS / Windows — build + tests + artifacts; Linux pluginval; ThreadSanitizer job — все зелёные.

Воспроизведение:

```bash
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build -C Release --output-on-failure
```

Host-валидация (Linux, Xvfb):

```bash
xvfb-run -a pluginval --validate build/Cresizer_artefacts/Release/VST3/Cresizer.vst3 \
  --strictness-level 10
```

ThreadSanitizer:

```bash
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DCMAKE_C_FLAGS="-fsanitize=thread -g -O1" \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -g -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan --target CresizerTests --parallel
TSAN_OPTIONS="halt_on_error=1" ./build-tsan/CresizerTests
```

---

# Team

* **fairchecker** — Backend / DSP / Mathematics
* **okeshiiish** — Frontend / GUI / JUCE
* **shugarm** — Integration / Testing / QA

---

# Technologies

* **C++**
* **JUCE**
* **CMake**
* **VST3**
* **Git / GitHub**

JUCE используется как основной C++ framework для реализации audio plugin и GUI.

---

# License

See `LICENSE` for details.
