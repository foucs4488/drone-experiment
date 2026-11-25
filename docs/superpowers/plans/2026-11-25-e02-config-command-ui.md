# E02 Configuration Command UI Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a testable Qt configuration panel that submits a typed standby command, tracks the agreed command lifecycle, and reports results without touching protocol bytes.

**Architecture:** A narrow E-owned command service interface isolates the controller from B. `ConfigController` owns the single outstanding-command state and history. `ConfigPanel` renders controller state. A deterministic test service and a visibly labeled demo service exercise the UI before B implements `RadarCommandClient`.

**Tech Stack:** C++17, Qt 6.12 Widgets/Core, CMake 4.4.5, Ninja 1.13.2, MSVC 2022 x64, CTest.

**Spec:** `docs/superpowers/specs/2026-11-25-e02-config-command-ui-design.md`

## Global Constraints

- E must never create or parse protocol `QByteArray`.
- Only command `0x1003` standby is enabled.
- ACK `0` means `ReceivedByRadar`, never success.
- `Timeout` means no ACK was received; `ResultUnconfirmed` means ACK `0` arrived but no final result arrived.
- `retryCount` starts at 0; failed retries count; ACK `0` stops retries.
- One outstanding command is allowed. Local duplicate submission returns `SubmitRejection::Busy` without calling the service.
- B guarantees accepted requests are delivered through `commandUpdated` after `sendStandby()` returns.
- The real B adapter is blocked until B publishes `radar_command_client.h` and implementation.
- All production behavior is written after a failing test is observed.

---

### Task 1: Domain Types and Controller Submission

**Files:**
- Create: `src/config/config_command.h`
- Create: `src/config/config_command_service.h`
- Create: `src/config/config_controller.h`
- Create: `src/config/config_controller.cpp`
- Create: `tests/unit/config/fake_config_command_service.h`
- Create: `tests/unit/config/config_controller_test.cpp`
- Create: `apps/command_center/config/CMakeLists.txt`

**Interfaces:**
- Produces: `radar::config::SubmitRejection`
- Produces: `radar::config::ConfigCommandType`
- Produces: `radar::config::ConfigCommandState`
- Produces: `radar::config::SubmitResult`
- Produces: `radar::config::ConfigResult`
- Produces: `radar::config::IConfigCommandService::sendStandby()`
- Produces: `radar::config::ConfigController::attach(IConfigCommandService *)`
- Produces: `radar::config::ConfigController::requestStandby()`

- [ ] **Step 1: Write the first failing controller test**

Create a custom test executable using literal expectations. The first test asserts that an idle controller sends standby once and enters `Sending`.

```cpp
// tests/unit/config/config_controller_test.cpp
#include "config_controller.h"
#include "fake_config_command_service.h"

#include <iostream>

int main() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);

    controller.requestStandby();

    if (service.standbyCalls() != 1) {
        std::cerr << "expected one standby call\n";
        return 1;
    }
    if (!controller.busy()) {
        std::cerr << "expected controller to be busy\n";
        return 1;
    }
    if (controller.currentState() != radar::config::ConfigCommandState::Sending) {
        std::cerr << "expected Sending state\n";
        return 1;
    }
    return 0;
}
```

Create a placeholder fake only sufficient for compilation:

```cpp
// tests/unit/config/fake_config_command_service.h
#pragma once

#include "config_command_service.h"

namespace radar::config {
class FakeConfigCommandService final : public IConfigCommandService {
public:
    SubmitResult sendStandby() override {
        ++standbyCalls_;
        SubmitResult result;
        result.accepted = true;
        result.requestId = nextRequestId_++;
        return result;
    }

    int standbyCalls() const { return standbyCalls_; }

private:
    int standbyCalls_ = 0;
    quint64 nextRequestId_ = 1;
};
}
```

- [ ] **Step 2: Add standalone CMake and run the test to verify RED**

`apps/command_center/config/CMakeLists.txt` must configure as a standalone project and define:

```cmake
cmake_minimum_required(VERSION 3.25)
project(RadarConfigStandalone LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Widgets)
include(CTest)

set(CONFIG_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../src/config")
set(TEST_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../tests/unit/config")

add_library(radar_config_core STATIC
    "${CONFIG_ROOT}/config_controller.cpp"
)
set_target_properties(radar_config_core PROPERTIES AUTOMOC ON)
target_include_directories(radar_config_core PUBLIC "${CONFIG_ROOT}")
target_link_libraries(radar_config_core PUBLIC Qt6::Core)

if(BUILD_TESTING)
    add_executable(config_controller_test "${TEST_ROOT}/config_controller_test.cpp")
    target_include_directories(config_controller_test PRIVATE "${TEST_ROOT}")
    target_link_libraries(config_controller_test PRIVATE radar_config_core)
    add_test(NAME config_controller COMMAND config_controller_test)
endif()
```

Run:

```powershell
cmake -S apps/command_center/config -B build/config -G Ninja `
  -DCMAKE_CXX_COMPILER=cl.exe `
  -DCMAKE_PREFIX_PATH="E:/APP/miniconda3/envs/drone-experiment/Library" `
  -DBUILD_TESTING=ON
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected RED: compilation fails because `config_controller.h` or controller behavior does not exist.

- [ ] **Step 3: Implement the minimal domain contract and submission behavior**

`config_command.h` defines the agreed literals:

```cpp
#pragma once

#include <QString>
#include <QMetaType>
#include <optional>

namespace radar::config {
enum class SubmitRejection { None, Busy, ServiceUnavailable, QueueError };
enum class ConfigCommandType { Standby };
enum class ConfigCommandState {
    Sending, ReceivedByRadar, Succeeded, Failed,
    ResultUnconfirmed, Timeout, TransportError, Busy, Cancelled
};

struct ConfigResult {
    quint64 requestId = 0;
    ConfigCommandType command = ConfigCommandType::Standby;
    ConfigCommandState state = ConfigCommandState::Sending;
    std::optional<qint8> ackValue;
    int retryCount = 0;
    QString error;
};

struct SubmitResult {
    bool accepted = false;
    quint64 requestId = 0;
    SubmitRejection rejection = SubmitRejection::None;
    QString error;
};
}

Q_DECLARE_METATYPE(radar::config::ConfigCommandType)
Q_DECLARE_METATYPE(radar::config::ConfigCommandState)
Q_DECLARE_METATYPE(radar::config::ConfigResult)
```

`config_command_service.h` defines:

```cpp
#pragma once

#include "config_command.h"
#include <QObject>

namespace radar::config {
class IConfigCommandService : public QObject {
    Q_OBJECT
public:
    explicit IConfigCommandService(QObject *parent = nullptr)
        : QObject(parent) {}
    virtual ~IConfigCommandService() = default;
    virtual SubmitResult sendStandby() = 0;
signals:
    void commandUpdated(radar::config::ConfigResult result);
};
}
```

`ConfigController` connects to the service, stores the accepted request ID, enters `Sending`, and exposes `busy()`, `currentState()`, `history()`, and `attach()`.

- [ ] **Step 4: Run the first test to verify GREEN**

Run:

```powershell
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected: `config_controller` passes.

- [ ] **Step 5: Commit Task 1**

```powershell
git add src/config tests/unit/config apps/command_center/config/CMakeLists.txt
git commit -m "feat(E): add configuration command controller core"
```

---

### Task 2: Duplicate Submission, ACK Transitions, and History

**Files:**
- Modify: `src/config/config_controller.h`
- Modify: `src/config/config_controller.cpp`
- Modify: `tests/unit/config/fake_config_command_service.h`
- Modify: `tests/unit/config/config_controller_test.cpp`

**Interfaces:**
- Consumes: `ConfigController::requestStandby()`
- Consumes: `IConfigCommandService::commandUpdated(ConfigResult)`
- Produces: `ConfigController::submissionRejected(SubmitRejection, QString)`
- Produces: `ConfigController::historyChanged()`
- Produces: `QVector<CommandRecord> ConfigController::history() const`

- [ ] **Step 1: Add failing tests for duplicate submission and ACK semantics**

Add separate test functions before `main()`:

```cpp
void testDuplicateSubmissionIsRejected() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);

    controller.requestStandby();
    controller.requestStandby();

    if (service.standbyCalls() != 1) throw std::runtime_error("service called twice");
    if (!controller.lastRejection().has_value()) throw std::runtime_error("no rejection");
    if (*controller.lastRejection() != radar::config::SubmitRejection::Busy)
        throw std::runtime_error("expected Busy");
}

void testAckZeroDoesNotCompleteCommand() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::ReceivedByRadar,
                        0, 0, {}});

    if (!controller.busy()) throw std::runtime_error("ACK 0 completed command");
    if (controller.currentState() != radar::config::ConfigCommandState::ReceivedByRadar)
        throw std::runtime_error("ACK 0 state not recorded");
    if (controller.history().at(0).ackValue != 0)
        throw std::runtime_error("ACK 0 not recorded");
}
```

Add equivalent tests with hand-derived expectations:

- ACK `1` enters `Succeeded` and clears `busy`.
- ACK `-1` enters `Failed` and clears `busy`.
- unknown request IDs do not change current state.
- immediate rejection results `ServiceUnavailable` and `QueueError` keep the controller idle and do not start a history record.
- history records requestId, submission timestamp, state, ACK and retry count.

- [ ] **Step 2: Run tests to verify RED**

```powershell
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected RED: duplicate rejection, result handling, and history behavior are missing.

- [ ] **Step 3: Implement duplicate rejection and result transitions**

In `requestStandby()`, guard the local pending request:

```cpp
if (pendingRequestId_) {
    lastRejection_ = SubmitRejection::Busy;
    emit submissionRejected(SubmitRejection::Busy, QStringLiteral("等待上一条命令完成"));
    return;
}
```

Implement `applyResult()` so only a matching request ID changes state:

```cpp
if (!pendingRequestId_ || result.requestId != *pendingRequestId_) return;
currentState_ = result.state;
activeRecord_.ackValue = result.ackValue;
activeRecord_.retryCount = result.retryCount;
activeRecord_.error = result.error;
if (isTerminal(result.state)) {
    pendingRequestId_.reset();
}
emit stateChanged(currentState_, result.error);
emit busyChanged(busy());
emit historyChanged();
```

`ReceivedByRadar` is non-terminal. `Succeeded`, `Failed`, `ResultUnconfirmed`, `Timeout`, `TransportError`, `Busy`, and `Cancelled` are terminal.

- [ ] **Step 4: Run all controller tests to verify GREEN**

```powershell
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected: all current tests pass.

- [ ] **Step 5: Commit Task 2**

```powershell
git add src/config/config_controller.* tests/unit/config
git commit -m "feat(E): track configuration command results"
```

---

### Task 3: Full Mock Scenario State Machine

**Files:**
- Modify: `src/config/config_controller.cpp`
- Modify: `tests/unit/config/fake_config_command_service.h`
- Modify: `tests/unit/config/config_controller_test.cpp`

**Interfaces:**
- Produces: correct handling of `ResultUnconfirmed`, `Timeout`, `TransportError`, `Busy`, and `Cancelled`
- Produces: `ConfigController::attach(nullptr)` and re-attachment safety

- [ ] **Step 1: Add failing terminal-state tests**

Use literal expected terminal states:

```cpp
service.emitResult({1, ConfigCommandType::Standby,
                    ConfigCommandState::ResultUnconfirmed,
                    0, 3, "final result missing"});
expect(controller.currentState() == ConfigCommandState::ResultUnconfirmed);
expect(!controller.busy());
expect(controller.history().at(0).retryCount == 3);
expect(controller.history().at(0).error == "final result missing");
```

Repeat for each terminal value with explicit assertions:

- `Timeout` with `ackValue == std::nullopt`;
- `TransportError`;
- asynchronous terminal `Busy`;
- `Cancelled`;
- re-attachment ignores a delayed result emitted by the old service.

For the re-attachment case, use two fake services and an explicit queued connection. Emit the old service result, process one event-loop turn, and assert that only the new request ID can alter controller state.

- [ ] **Step 2: Run tests to verify RED**

```powershell
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected RED: at least one terminal transition or detach behavior fails.

- [ ] **Step 3: Implement terminal handling and attachment generation**

`attach(service)` must:

1. Disconnect the existing `QMetaObject::Connection`.
2. Increment `attachmentGeneration_`.
3. Capture the generation in the new connection lambda.
4. Ignore results whose captured generation no longer matches.

`detach()` must disconnect and clear the service pointer. `attach(nullptr)` is equivalent to `detach()`.

- [ ] **Step 4: Run tests to verify GREEN**

```powershell
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected: all state, busy, history and re-attachment tests pass.

- [ ] **Step 5: Commit Task 3**

```powershell
git add src/config/config_controller.* tests/unit/config
git commit -m "feat(E): complete mock command lifecycle"
```

---

### Task 4: Configuration Panel and Standalone Demo

**Files:**
- Create: `apps/command_center/config/config_panel.h`
- Create: `apps/command_center/config/config_panel.cpp`
- Create: `apps/command_center/config/demo_command_service.h`
- Create: `apps/command_center/config/demo_command_service.cpp`
- Create: `apps/command_center/config/main.cpp`
- Modify: `apps/command_center/config/CMakeLists.txt`

**Interfaces:**
- Consumes: `ConfigController`
- Consumes: `IConfigCommandService`
- Produces: `radar_config_ui` library
- Produces: `radar_config_demo` executable

- [ ] **Step 1: Add a failing UI behavior test**

Create `tests/unit/config/config_panel_test.cpp` with an offscreen Qt test that constructs the panel over a deterministic fake service and verifies:

```cpp
FakeConfigCommandService service;
ConfigController controller;
controller.attach(&service);
ConfigPanel panel(&controller);
expect(panel.standbyButtonEnabled());
expect(!panel.searchButtonEnabled());
expect(!panel.ipButtonEnabled());
panel.clickStandby();
expect(!panel.standbyButtonEnabled());
expect(panel.statusText() == QStringLiteral("发送中"));
```

Expose read-only test-visible accessors only for state needed by consumers, not widget internals.

- [ ] **Step 2: Run test to verify RED**

```powershell
$env:QT_QPA_PLATFORM='offscreen'
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

Expected RED: `ConfigPanel` does not exist.

- [ ] **Step 3: Implement the minimal panel**

`ConfigPanel` contains:

- an explicit `模拟模式` banner;
- current status label;
- enabled standby button;
- disabled search, tracking, position, IP, frequency, clutter and compensation controls;
- operation-history table;
- recent error label.

On click, it calls `ConfigController::requestStandby()`. It never creates bytes or references protocol/network headers.

`DemoCommandService` returns accepted requests and offers visible demo controls for:

- ACK 0;
- ACK 0 then ACK 1;
- ACK -1;
- no final result;
- timeout;
- transport error.

Every demo result is labeled as simulated.

- [ ] **Step 4: Run UI and controller tests to verify GREEN**

```powershell
$env:QT_QPA_PLATFORM='offscreen'
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
.\build\config\radar_config_demo.exe --check
```

Expected: all tests pass and demo check exits 0.

- [ ] **Step 5: Commit Task 4**

```powershell
git add apps/command_center/config tests/unit/config
git commit -m "feat(E): add standby configuration panel"
```

---

### Task 5: Documentation and Verification Evidence

**Files:**
- Modify: `docs/testing/test-cases.md`
- Modify: `docs/testing/regression-log.md`
- Create: `docs/work-logs/2026-11-25-member-e-e02.md`

**Interfaces:**
- Consumes: actual command output from Tasks 1–4
- Produces: traceable test evidence and known limitations

- [ ] **Step 1: Run the complete E-owned suite**

```powershell
$env:QT_QPA_PLATFORM='offscreen'
cmake -S apps/command_center/config -B build/config -G Ninja `
  -DCMAKE_CXX_COMPILER=cl.exe `
  -DCMAKE_PREFIX_PATH="E:/APP/miniconda3/envs/drone-experiment/Library" `
  -DBUILD_TESTING=ON
cmake --build build/config --parallel
ctest --test-dir build/config --output-on-failure
```

- [ ] **Step 2: Record actual results**

Record exact pass/fail counts, build commit, MSVC/Qt versions, and the limitation that B integration is not implemented. Do not mark CFG-001 through CFG-006 as fully passed without the B fixture.

- [ ] **Step 3: Run formatting/consistency checks**

```powershell
git diff --check
rg -n "TBD|TODO|FIXME" src/config apps/command_center/config tests/unit/config
```

Expected: no diff errors and no placeholders.

- [ ] **Step 4: Commit Task 5**

```powershell
git add docs/testing docs/work-logs
git commit -m "test(E): record E02 mock command results"
```

---

### Task 6: Deferred B Integration

**Status:** Blocked until B publishes `radar_command_client.h`, implementation, tests, and `radar_config_fixture`.

**Files when unblocked:**
- Create: `src/config/radar_config_service_adapter.h`
- Create: `src/config/radar_config_service_adapter.cpp`
- Modify: `apps/command_center/config/CMakeLists.txt`
- Modify: `tests/integration/network/config_command_integration_test.cpp`

**Interfaces:**
- Consumes: `radar::network::RadarCommandClient::sendStandby()`
- Consumes: `radar::network::RadarCommandClient::commandUpdated(CommandResult)`
- Produces: `radar::config::RadarConfigServiceAdapter`

Do not implement this task by creating a local copy of B's types. Start only after B's public header exists on `develop`.
