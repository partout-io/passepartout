// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#include "MainThreadQueue.h"
#include "../shared/UnimplementedFeatures.h"
#include "business/strategy/ConfigurationFiles.h"
#include "business/managers/ProfileManager.h"
#include "../shared/business/strategy/FileProfileRepository.h"
#include "business/strategy/FilePreferencesRepository.h"
#include "../shared/business/extensions/Models+Business.h"
#include "context/ContextExtensions.h"
#include <atomic>
#include <partout/tunnel/Tunnel.h>
#include "business/strategy/FakeTunnelStrategy.h"
#include "ObservableFixture.h"
#include "business/managers/ProfileManager.h"
#include "business/strategy/HttpClient.h"
#include "observables/ProfileObservable.h"
#include "observables/TunnelObservable.h"
#include "ui/platform/ModalConfigurationPicker.h"
#include "ui/extensions/Models+UI.h"
#include <algorithm>
#include <cassert>
#include <system_error>
#include <fstream>
#include <chrono>
#include <iostream>
#include <future>
#include <new>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif

namespace {
const std::string TestId = "abcdef01-2345-4678-9abc-000000000001";
const std::string QueuedImportId = "abcdef01-2345-4678-9abc-000000000002";
const std::string FirstId = "abcdef01-2345-4678-9abc-000000000003";
const std::string SecondId = "abcdef01-2345-4678-9abc-000000000004";
const std::string EventProfileId = "abcdef01-2345-4678-9abc-000000000005";
const std::string SelectedValidId = "abcdef01-2345-4678-9abc-000000000006";
const std::string SuppressionId = "abcdef01-2345-4678-9abc-000000000007";
const std::string EarlierId = "abcdef01-2345-4678-9abc-000000000008";
const std::string LaterId = "abcdef01-2345-4678-9abc-000000000009";
const std::string ZuluId = "abcdef01-2345-4678-9abc-000000000010";
const std::string UnindexedId = "abcdef01-2345-4678-9abc-000000000011";
const std::string ImportedId = "abcdef01-2345-4678-9abc-000000000012";
const std::string BatchId = "abcdef01-2345-4678-9abc-000000000013";
const std::string GoodId = "abcdef01-2345-4678-9abc-000000000014";
const std::string EncryptedId = "abcdef01-2345-4678-9abc-000000000015";

std::string BatchProfileId(std::size_t index) {
    return "ABCDEF01-2345-4678-9ABC-" + std::to_string(100000000000ULL + index);
}

Passepartout::Profile Example(std::string id = TestId, std::string name = "Example") {
    Passepartout::Profile p{};
    p.id = std::move(id);
    p.name = std::move(name);
    Partout::Models::TaggedModuleCustom custom{};
    custom.value.innerType.value = Partout::Models::ModuleType::Provider;
    custom.value.json = {{"id", "provider-id"}};
    p.modules.push_back(custom);
    p.activeModulesIds.push_back("provider-id");
    return p;
}

// A file-backed stand-in for OS registration; connection applies the same
// transformation as the Windows plugin after reading the saved profile by ID.
class PersistedTunnel final : public Partout::TunnelStrategy {
public:
    std::filesystem::path directory;
    Passepartout::FakeTunnelStrategy state;
    Passepartout::Profile connection;
    explicit PersistedTunnel(std::filesystem::path path) : directory(std::move(path)) {}
    std::vector<Partout::Models::TunnelSnapshot> Fetch() override { return state.Fetch(); }
    void Save(const Passepartout::Profile &profile) override {
        state.Save(profile);
    }
    void Connect(const std::string &id) override {
        const auto original = Passepartout::FileProfileRepository::Fetch(directory, id);
        assert(original.id == id);
        connection = Passepartout::Profiles::WithoutUnimplementedFeatures(original, [](const auto &) {});
        state.Save(original);
        state.Connect(id);
    }
    void Disconnect(const std::string &id) override { state.Disconnect(id); }
    void Remove(const std::string &id) override { state.Remove(id); }
};

template<typename Action>
void Rejects(Action action) {
    bool rejected = false;
    try {
        action();
    } catch (...) {
        rejected = true;
    }
    assert(rejected);
}
class ControlledTunnel final : public Partout::TunnelStrategy {
public:
    Passepartout::FakeTunnelStrategy fake;
    std::map<std::string, std::string> registered_names;
    bool enforce_unique_names = false;
    Passepartout::RegistrationReader RegistrationReader() {
        return [this] {
            return Passepartout::TunnelRegistrations(registered_names.begin(), registered_names.end());
        };
    }
    bool fail_connect = false;
    bool delayed_connect = false;
    bool fail_fetch = false;
    bool delayed_disconnect = false;
    bool fail_disconnect = false;
    bool fail_remove = false;
    bool fail_save = false;
    bool lose_observation_on_disconnect = false;
    unsigned removal_attempts = 0;
    std::map<std::string, Partout::PartoutError> observation_errors;
    std::vector<std::string> events;
    std::vector<Partout::Models::TunnelSnapshot> Fetch() override {
        if (fail_fetch) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
        auto result = fake.Fetch();
        result.erase(std::remove_if(result.begin(), result.end(), [&](const auto &info) {
            return observation_errors.find(info.id) != observation_errors.end();
        }), result.end());
        return result;
    }

    std::map<std::string, Partout::PartoutError> ObservationErrors() const override {
        return observation_errors;
    }

    void Save(const Passepartout::Profile &p) override {
        events.push_back("save:" + p.id);
        if (fail_save) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
        if (enforce_unique_names) {
            for (const auto &[id, name] : registered_names) {
                if (id != p.id && Passepartout::Profiles::NamesEqual(name, p.name))
                    throw Partout::PartoutError({Partout::Models::PartoutErrorCode::conflict});
            }
            registered_names[p.id] = p.name;
        }
        fake.Save(p);
    }

    void Connect(const std::string &id) override {
        events.push_back("connect:" + id);
        if (fail_connect) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
        if (delayed_connect) fake.SetStatus(id, Partout::Models::TunnelStatus::activating);
        else fake.Connect(id);
    }

    void Disconnect(const std::string &id) override {
        events.push_back("disconnect:" + id);
        if (fail_disconnect) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
        const auto states = fake.Fetch();
        const bool exists = std::any_of(states.begin(), states.end(), [&](const auto &state) { return state.id == id; });
        if (delayed_disconnect && exists) fake.SetStatus(id, Partout::Models::TunnelStatus::deactivating);
        else fake.Disconnect(id);
        if (lose_observation_on_disconnect) observation_errors.insert_or_assign(id, Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure}));
    }

    void Remove(const std::string &id) override {
        ++removal_attempts;
        if (fail_remove) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure});
        registered_names.erase(id);
        fake.Remove(id);
    }
};
struct Gate {
    std::promise<void> entered;
    std::promise<void> release;
};
class FailingImportRepository final : public Passepartout::ProfileRepository {
public:
    bool fail_remove = false;
    std::vector<Passepartout::Profile> stored;
    std::vector<Passepartout::Profile> Fetch() override {
        return stored;
    }

    void Save(const Passepartout::Profile &profile) override {
        stored.push_back(profile);
        throw Passepartout::StorageException(Passepartout::StorageException::Code::Write);
    }

    void Remove(const std::string &) override {
        if (fail_remove) throw Passepartout::StorageException(Passepartout::StorageException::Code::Write);
        stored.clear();
    }
};
class BlockingTunnel final : public Partout::TunnelStrategy {
public:
    explicit BlockingTunnel(std::shared_ptr<Gate> gate) : gate_(std::move(gate)) {}

    std::vector<Partout::Models::TunnelSnapshot> Fetch() override {
        return fake_.Fetch();
    }

    void Save(const Passepartout::Profile &p) override {
        fake_.Save(p);
    }

    void Connect(const std::string &id) override {
        gate_->entered.set_value();
        gate_->release.get_future().wait();
        fake_.Connect(id);
    }

    void Disconnect(const std::string &id) override {
        fake_.Disconnect(id);
    }

    void Remove(const std::string &id) override {
        fake_.Remove(id);
    }
private:
    std::shared_ptr<Gate> gate_;
    Passepartout::FakeTunnelStrategy fake_;
};
void Wait(Passepartout::Tests::ObservableFixture &session) {
    for (;;) {
        assert(session.executor.WaitIdle(std::chrono::seconds(5)));
        const auto revision = session.executor.CurrentActivity().revision;
        Passepartout::Tests::MainThreadQueue::Drain();
        if (session.executor.CurrentActivity().revision == revision) return;
    }
}
struct Cancellation {
    std::mutex mutex;
    std::condition_variable changed;
    bool entered = false;
    bool canceled = false;
    void Block() {
        std::unique_lock lock(mutex);
        entered = true;
        changed.notify_all();
        changed.wait(lock, [&] { return canceled; });
        throw Partout::PartoutError({Partout::Models::PartoutErrorCode::operationCancelled});
    }

    void WaitForEntry() {
        std::unique_lock lock(mutex);
        assert(changed.wait_for(lock, std::chrono::seconds(2), [&] { return entered; }));
    }

    void Cancel() noexcept {
        std::lock_guard lock(mutex);
        canceled = true;
        changed.notify_all();
    }
};
class CancelableTunnel final : public Partout::TunnelStrategy {
public:
    explicit CancelableTunnel(std::shared_ptr<Cancellation> cancellation) : cancellation_(std::move(cancellation)) {}

    std::vector<Partout::Models::TunnelSnapshot> Fetch() override {
        cancellation_->Block();
        return {};
    }

    void Save(const Passepartout::Profile &) override {}

    void Connect(const std::string &) override {}

    void Disconnect(const std::string &) override {}

    void Remove(const std::string &) override {}

    void Cancel() noexcept override {
        cancellation_->Cancel();
    }
private:
    std::shared_ptr<Cancellation> cancellation_;
};
class CancelableFiles final : public Passepartout::ConfigurationFiles {
public:
    explicit CancelableFiles(std::shared_ptr<Cancellation> cancellation)
        : cancellation_(std::move(cancellation)) {}

    std::size_t Count() const override {
        return 1;
    }

    std::size_t SelectionFailures() const override {
        return 0;
    }

    Passepartout::ConfigurationSource Read(std::size_t) const override {
        cancellation_->Block();
        return {};
    }

    void Cancel() const noexcept override {
        cancellation_->Cancel();
    }
private:
    std::shared_ptr<Cancellation> cancellation_;
};
void TestShutdown(const std::filesystem::path &root) {
    const auto tunnel = std::make_shared<Cancellation>();
    {
        Passepartout::Tests::ObservableFixture session(std::make_unique<Passepartout::FileProfileRepository>(root / "cancel-tunnel"), {},
            std::make_unique<Partout::Tunnel>(std::make_unique<CancelableTunnel>(tunnel)));
        tunnel->WaitForEntry();
    }
    assert(tunnel->canceled);
    const auto files = std::make_shared<Cancellation>();
    {
        Passepartout::Tests::ObservableFixture session(std::make_unique<Passepartout::FileProfileRepository>(root / "cancel-files"), {},
            std::make_unique<Partout::Tunnel>(std::make_unique<Passepartout::FakeTunnelStrategy>()));
        Wait(session);
        session.profiles.ImportFiles(std::make_shared<CancelableFiles>(files));
        files->WaitForEntry();
    }
    assert(files->canceled);
}

void TestObservableOrdering(const std::filesystem::path &root) {
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *backend = strategy.get();
    Passepartout::Tests::ObservableFixture context(
        std::make_unique<Passepartout::FileProfileRepository>(root / "observable-ordering"),
        [](const std::string &, const std::string &, const std::optional<std::string> &) {
            return Example(QueuedImportId);
        },
        std::make_unique<Partout::Tunnel>(std::move(strategy))
    );
    Wait(context);
    auto gate = std::make_shared<Gate>();
    auto entered = gate->entered.get_future();
    context.executor.Post([gate] {
        gate->entered.set_value();
        gate->release.get_future().wait();
    });
    assert(entered.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    context.profiles.ImportFiles(std::make_shared<Passepartout::MemoryConfigurationFiles>(
        std::vector<Passepartout::ConfigurationSource>{{"queued", "configuration"}}
    ));
    assert(context.profiles.Snapshot().busy);
    assert(!context.tunnel.Snapshot().busy);
    context.tunnel.Connect(Example(QueuedImportId));
    assert(context.tunnel.Snapshot().busy);
    assert(context.executor.CurrentActivity().foreground);
    gate->release.set_value();
    Wait(context);
    assert(!context.profiles.Snapshot().busy && !context.tunnel.Snapshot().busy);
    assert(!context.profiles.Snapshot().failure.has_value());
    assert(context.profiles.Snapshot().profiles.size() == 1);
    assert(context.tunnel.Snapshot().tunnels.front().status.value == Passepartout::Status::connected);
    assert((backend->events == std::vector<std::string>{"save:" + QueuedImportId, "connect:" + QueuedImportId}));
}

void TestIndependentObservableState(const std::filesystem::path &root) {
    auto strategy = std::make_unique<ControlledTunnel>();
    strategy->fail_connect = true;
    Passepartout::Tests::ObservableFixture context(
        std::make_unique<Passepartout::FileProfileRepository>(root / "independent-state"), {},
        std::make_unique<Partout::Tunnel>(std::move(strategy))
    );
    Wait(context);
    context.profiles.ImportFailed();
    context.tunnel.Connect(Example("missing"));
    Wait(context);
    assert(context.profiles.Snapshot().failure.has_value());
    assert(context.tunnel.Snapshot().errors.failure.has_value());
    context.profiles.ClearOperationError();
    assert(!context.profiles.Snapshot().failure.has_value());
    assert(context.tunnel.Snapshot().errors.failure.has_value());
    context.tunnel.ClearOperationError();
    assert(!context.tunnel.Snapshot().errors.failure.has_value());
}

void TestMainThreadDelivery() {
    using Passepartout::MainThread;
    using Passepartout::Worker;
    std::vector<int> delivered;
    {
        MainThread owner;
        Worker worker;
        worker.Post([&] {
            owner.Post([&] { delivered.push_back(1); });
            owner.Post([&] { delivered.push_back(2); });
        });
        assert(worker.WaitIdle(std::chrono::seconds(5)));
        assert(delivered.empty());
        Passepartout::Tests::MainThreadQueue::Drain();
        assert((delivered == std::vector<int>{1, 2}));
        worker.Post([&] { owner.Post([&] { delivered.push_back(3); }); });
        assert(worker.WaitIdle(std::chrono::seconds(5)));
    }
    // Destruction invalidates already queued completions.
    Passepartout::Tests::MainThreadQueue::Drain();
    assert((delivered == std::vector<int>{1, 2}));
}

void TestStateNotifications(const std::filesystem::path &root) {
    Passepartout::Tests::ObservableFixture context(
        std::make_unique<Passepartout::FileProfileRepository>(root / "state-notifications"), {},
        std::make_unique<Partout::Tunnel>(std::make_unique<ControlledTunnel>())
    );
    Wait(context);
    std::mutex delivery_mutex;
    std::vector<std::thread::id> deliveries;
    const auto enqueue = [&] {
        context.profiles.Snapshot();
        context.tunnel.Snapshot();
        std::lock_guard lock(delivery_mutex);
        deliveries.push_back(std::this_thread::get_id());
    };
    const auto profile_subscription = context.profiles.changes.Subscribe(enqueue);
    const auto tunnel_subscription = context.tunnel.changes.Subscribe(enqueue);
    std::atomic<std::size_t> other_deliveries{0};
    const auto other_subscription = context.profiles.changes.Subscribe([&] { ++other_deliveries; });
    context.profiles.ImportFailed();
    assert(other_deliveries > 0);
    context.tunnel.Connect(Example("notification"));
    Wait(context);
    // Every publication is delivered on the owning main thread.
    {
        std::lock_guard lock(delivery_mutex);
        assert(std::all_of(deliveries.begin(), deliveries.end(), [](auto thread) {
            return thread == std::this_thread::get_id();
        }));
    }
    // The consumer reads the latest state on its own thread, without a timer.
    assert(context.profiles.Snapshot().failure);
    assert(!context.tunnel.Snapshot().tunnels.empty());
    context.profiles.changes.Unsubscribe(profile_subscription);
    context.tunnel.changes.Unsubscribe(tunnel_subscription);
    const auto count = deliveries.size();
    context.profiles.ClearOperationError();
    context.tunnel.Disconnect("notification");
    Wait(context);
    assert(deliveries.size() == count);
    const auto other_count = other_deliveries.load();
    assert(other_count > 1); // Unsubscribing one view leaves the other subscribed.
    context.profiles.changes.Unsubscribe(other_subscription);
    context.profiles.ImportFailed();
    assert(other_deliveries == other_count);
}

void TestObservationAfterOperationFailure(const std::filesystem::path &root) {
    auto repository = std::make_unique<Passepartout::FileProfileRepository>(root / "observe-after-failure");
    repository->Save(Example());
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *backend = strategy.get();
    Passepartout::Tests::ObservableFixture context(
        std::move(repository), {}, std::make_unique<Partout::Tunnel>(std::move(strategy))
    );
    Wait(context);
    backend->fail_connect = true;
    context.tunnel.Connect(Example(TestId));
    Wait(context);
    const auto operation_error = context.tunnel.Snapshot().errors.failure.has_value();
    assert(operation_error);
    backend->fail_fetch = true;
    context.tunnel.Refresh();
    Wait(context);
    assert(!context.tunnel.Snapshot().available);
    assert(context.tunnel.Snapshot().errors.failure.has_value() == operation_error);
    backend->fail_fetch = false;
    backend->fake.Connect(TestId);
    context.tunnel.Refresh();
    Wait(context);
    const auto state = context.tunnel.Snapshot();
    assert(state.available);
    assert(state.errors.failure.has_value() == operation_error);
    assert(state.tunnels.front().status.value == Passepartout::Status::connected);
}

void TestRemovalObservation() {
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *backend = strategy.get();
    backend->fake.Save(Example());
    backend->fake.Connect(TestId);
    backend->observation_errors.insert_or_assign(TestId, Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure}));
    Partout::Tunnel tunnel(std::move(strategy));
    Rejects([&] {
        tunnel.Remove(TestId);
    });
    assert(backend->removal_attempts == 0 && backend->events.empty());
    backend->observation_errors.clear();
    backend->lose_observation_on_disconnect = true;
    Rejects([&] {
        tunnel.Remove(TestId);
    });
    assert(backend->removal_attempts == 0);
    assert(backend->fake.Fetch().size() == 1);
    backend->observation_errors.clear();
    tunnel.Remove(TestId);
    assert(backend->removal_attempts == 1 && backend->fake.Fetch().empty());
}

void TestPendingActivation(const std::filesystem::path &root) {
    auto repository = std::make_unique<Passepartout::FileProfileRepository>(root / "pending");
    repository->Save(Example(FirstId));
    repository->Save(Example(SecondId));
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *backend = strategy.get();
    backend->delayed_disconnect = true;
    backend->delayed_connect = true;
    Passepartout::Tests::ObservableFixture session(
        std::move(repository), {}, std::make_unique<Partout::Tunnel>(std::move(strategy))
    );
    Wait(session);
    backend->fake.Save(Example(FirstId));
    backend->fake.Connect(FirstId);
    session.tunnel.Connect(Example(SecondId));
    Wait(session);
    assert(session.tunnel.Snapshot().pending_profile == SecondId);
    session.tunnel.Refresh();
    Wait(session);
    assert(session.tunnel.Snapshot().pending_profile == SecondId);
    backend->fake.Disconnect(FirstId);
    session.tunnel.Refresh();
    Wait(session);
    assert(session.tunnel.Snapshot().pending_profile == SecondId);
    backend->fake.Connect(SecondId);
    session.tunnel.Refresh();
    Wait(session);
    assert(!session.tunnel.Snapshot().pending_profile);

    // Failed activation clears the UI request and retains the tunnel error context.
    backend->delayed_disconnect = false;
    session.tunnel.Connect(Example(FirstId));
    Wait(session);
    assert(session.tunnel.Snapshot().pending_profile == FirstId);
    backend->fake.Disconnect(FirstId);
    session.tunnel.Refresh();
    Wait(session);
    assert(!session.tunnel.Snapshot().pending_profile);
    assert(session.tunnel.Snapshot().errors.failure.has_value());

    session.tunnel.Connect(Example(SecondId));
    Wait(session);
    assert(session.tunnel.Snapshot().pending_profile == SecondId);
    session.tunnel.Disconnect(SecondId);
    Wait(session);
    assert(!session.tunnel.Snapshot().pending_profile && !session.tunnel.Snapshot().errors.failure.has_value());
    session.tunnel.Connect(Example(SecondId));
    Wait(session);
    session.profiles.Remove({SecondId});
    Wait(session);
    assert(!session.tunnel.Snapshot().pending_profile && !session.tunnel.Snapshot().errors.failure.has_value());
    session.tunnel.Refresh();
    Wait(session);
    assert(session.tunnel.Snapshot().tunnels.size() == 1);
    assert(session.tunnel.Snapshot().tunnels.front().id == FirstId);
}

void TestRestartAfterRename(const std::filesystem::path &root) {
    using namespace Passepartout;
    auto repository = std::make_unique<FileProfileRepository>(root / "restart-rename");
    repository->Save(Example(FirstId, "Office"));
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *native = strategy.get();
    native->enforce_unique_names = true;
    native->Save(Example(FirstId, "Home"));
    native->fake.Connect(FirstId);
    native->events.clear();
    Tests::ObservableFixture session(std::move(repository), {}, std::make_unique<Partout::Tunnel>(std::move(strategy)),
        native->RegistrationReader());
    Wait(session);
    assert(native->events.empty() && native->registered_names.at(FirstId) == "Home");
    session.tunnel.Connect(Example(FirstId, "Office"));
    Wait(session);
    assert(native->events.empty());
    native->fake.Disconnect(FirstId);
    session.tunnel.Refresh();
    Wait(session);
    assert(native->registered_names.at(FirstId) == "Office");
    session.tunnel.Refresh();
    Wait(session);
    assert((native->events == std::vector<std::string>{"save:" + FirstId}));
}

void TestRegistrationRecovery(const std::filesystem::path &root) {
    using namespace Passepartout;
    auto repository = std::make_unique<FileProfileRepository>(root / "registration-recovery");
    repository->Save(Example(FirstId, "North"));
    repository->Save(Example(SecondId, "South"));
    repository->Save(Example(ImportedId, "Unchanged"));
    repository->Save(Example(BatchId, "Missing"));
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *native = strategy.get();
    native->enforce_unique_names = true;
    native->Save(Example(FirstId, "South"));
    native->Save(Example(SecondId, "North"));
    native->Save(Example(ImportedId, "Unchanged"));
    native->Save(Example(TestId, "Untracked"));
    native->events.clear();
    native->fail_fetch = true;
    Tests::ObservableFixture session(std::move(repository), {}, std::make_unique<Partout::Tunnel>(std::move(strategy)),
        native->RegistrationReader());
    Wait(session);
    assert(native->events.empty() && !session.tunnel.Snapshot().errors.failure);
    native->fail_fetch = false;
    native->fail_save = true;
    session.tunnel.Refresh();
    Wait(session);
    assert(!session.tunnel.Snapshot().errors.failure);
    native->fail_save = false;
    session.tunnel.Refresh();
    Wait(session);
    assert(!session.tunnel.Snapshot().errors.failure);
    assert(native->registered_names.at(FirstId) == "North");
    assert(native->registered_names.at(SecondId) == "South");
    assert(native->registered_names.at(BatchId) == "Missing");
    assert(native->registered_names.at(TestId) == "Untracked");
    assert(std::count(native->events.begin(), native->events.end(), "save:" + ImportedId) == 0);
    const auto events = native->events;
    session.profiles.Load();
    Wait(session);
    assert(native->events == events);
    // Matching names never authorize removing another registration.
    const auto removals = native->removal_attempts;
    session.tunnel.Connect(Example(BatchId, "Untracked"));
    Wait(session);
    const auto failure = session.tunnel.Snapshot().errors.failure;
    assert(failure && failure->Code().value == Models::AppErrorCode::existingProfileName);
    assert(native->removal_attempts == removals && native->registered_names.at(TestId) == "Untracked");
}

void TestRenamedHandover(const std::filesystem::path &root, bool delayed, bool restart = false) {
    using namespace Passepartout;
    auto repository = std::make_unique<FileProfileRepository>(root / (restart ? "restart-handover" : delayed ? "slow-rename" : "rename"));
    // The target sorts before the owner so UUID order cannot release the name for us.
    const auto owner = Example(SecondId, "Home");
    const auto target = Example(FirstId, "HOME");
    repository->Save(restart ? Example(owner.id, "Work") : owner);
    auto strategy = std::make_unique<ControlledTunnel>();
    auto *native = strategy.get();
    native->enforce_unique_names = true;
    native->delayed_disconnect = delayed;
    if (restart) {
        native->Save(owner);
        native->fake.Connect(owner.id);
        repository->Save(target);
    }
    Tests::ObservableFixture session(std::move(repository),
        [target](const auto &, const auto &, const auto &) { return target; },
        std::make_unique<Partout::Tunnel>(std::move(strategy)), native->RegistrationReader());
    Wait(session);
    if (!restart) {
        session.tunnel.Connect(owner);
        Wait(session);
        session.executor.Post([&] {
            const auto edited = Example(owner.id, "Office");
            session.profile_manager.Update(owner, edited);
            session.profile_manager.Update(edited, Example(owner.id, "Work"));
            session.profile_manager.ImportText("config", target.name);
        });
        Wait(session);
    }
    assert(!session.tunnel.Snapshot().errors.failure);
    assert(native->registered_names.size() == 1 && native->registered_names.at(owner.id) == owner.name);
    assert(native->fake.Fetch().front().status.value == Partout::Models::TunnelStatus::active);
    session.tunnel.Connect(target);
    Wait(session);
    if (delayed) {
        assert(session.tunnel.Snapshot().pending_profile == target.id);
        assert(native->removal_attempts == 0);
        native->fake.Disconnect(owner.id);
        session.tunnel.Refresh();
        Wait(session);
    }
    session.tunnel.Refresh();
    Wait(session);
    assert(!session.tunnel.Snapshot().errors.failure && !session.tunnel.Snapshot().pending_profile);
    assert(native->registered_names.at(owner.id) == "Work");
    assert(native->registered_names.at(target.id) == target.name);
    assert(native->removal_attempts == 1);
    assert(std::count(native->events.begin(), native->events.end(), "connect:" + target.id) == 1);
}

void TestProfileEvents(const std::filesystem::path &root) {
    auto repository = std::make_unique<Passepartout::FileProfileRepository>(root / "profile-events");
    const auto original = Example(EventProfileId);
    repository->Save(original);
    auto backend = std::make_unique<ControlledTunnel>();
    auto *native = backend.get();
    Passepartout::Tests::ObservableFixture session(
        std::move(repository), {}, std::make_unique<Partout::Tunnel>(std::move(backend))
    );
    Wait(session);
    session.tunnel.Connect(original);
    Wait(session);
    const auto operations = native->events;
    auto edited = original;
    edited.name = "Edited";
    session.executor.Post([&] { session.profile_manager.Update(original, edited); });
    Wait(session);
    assert(session.profiles.FindProfile(original.id)->name == edited.name);
    assert(native->events == operations);
    assert(session.tunnel.Snapshot().tunnels.front().isEnabled);
    // Delete through the manager, bypassing ProfileObservable entirely.
    session.executor.Post([&] { session.profile_manager.Remove(original.id); });
    Wait(session);
    assert(session.tunnel.Snapshot().tunnels.empty());
    assert(session.profile_manager.Profiles().empty());
    assert(session.profiles.Snapshot().profiles.empty());
    assert(!session.profiles.FindProfile(original.id));
    // A manager reload also refreshes the observable without its Load action.
    Passepartout::FileProfileRepository(root / "profile-events").Save(original);
    session.executor.Post([&] { session.profile_manager.Load(); });
    Wait(session);
    assert(session.profiles.Snapshot().loaded);
    assert(session.profiles.FindProfile(original.id) == original);

    auto failing = std::make_unique<FailingImportRepository>();
    failing->stored = {original};
    failing->fail_remove = true;
    auto *storage = failing.get();
    Passepartout::ProfileManager manager(std::move(failing), {});
    manager.Load();
    std::vector<Passepartout::Models::Event> events;
    const auto subscription = manager.events.Subscribe([&](const auto &event) { events.push_back(event); });
    // The repository rejects every save. An unchanged update must skip it and emit no event.
    manager.Update(original, original);
    assert(events.empty());
    Rejects([&] { manager.Update(edited, edited); });
    Rejects([&] { manager.Remove(original.id); });
    assert(events.empty());
    storage->fail_remove = false;
    manager.Remove(original.id);
    assert(events.size() == 1);
    assert(std::get<Passepartout::Models::ProfileEventDelete>(events.front()).ids ==
        std::vector<std::string>{original.id});
    manager.events.Unsubscribe(subscription);
    storage->stored = {original};
    manager.Load();
    manager.Remove(original.id);
    assert(events.size() == 1);
}

void TestRemovalTargets(const std::filesystem::path &root) {
    const auto directory = root / "removal-targets";
    auto repository = std::make_unique<Passepartout::FileProfileRepository>(directory);
    repository->Save(Example(FirstId));
    repository->Save(Example(SecondId));
    Passepartout::Tests::ObservableFixture session(std::move(repository), {}, std::make_unique<Partout::Tunnel>(std::make_unique<Passepartout::FakeTunnelStrategy>()));
    auto &profiles = session.profiles;
    Wait(session);
    const std::vector<std::string> targets{FirstId, SecondId};
    auto state = profiles.Snapshot();
    assert(state.CanAcceptInput());
    state.passphrase_source_name = "encrypted";
    assert(!state.CanAcceptInput());
    state.passphrase_source_name.reset();
    assert(Passepartout::ProfileObservable::CanRemove(state, targets));
    assert(!Passepartout::ProfileObservable::CanRemove(state, {}));
    assert(!Passepartout::ProfileObservable::CanRemove(state, {"missing"}));
    state.busy = true;
    assert(!state.CanAcceptInput());
    assert(!Passepartout::ProfileObservable::CanRemove(state, targets));
    state.busy = false;
    state.loaded = false;
    assert(!state.CanAcceptInput());
    assert(!Passepartout::ProfileObservable::CanRemove(state, targets));

    // A stale target invalidates the whole batch before any local mutation.
    session.profiles.Remove({FirstId, "missing"});
    Wait(session);
    assert(profiles.Snapshot().failure.has_value());
    assert(Passepartout::FileProfileRepository(directory).Fetch().size() == 2);
    profiles.ClearOperationError();
    profiles.Remove({FirstId, FirstId});
    Wait(session);
    assert(!profiles.Snapshot().failure.has_value());
    assert(Passepartout::FileProfileRepository(directory).Fetch().size() == 1);
    // Confirmation/menu targets are revalidated without deleting a new selection.
    profiles.Remove(targets);
    Wait(session);
    assert(profiles.Snapshot().profiles.front().id == SecondId);
}

void TestModalPicker() {
    Passepartout::ModalConfigurationPicker *active = nullptr;
    bool cancel = false;
    bool dismiss = false;
    Passepartout::ModalConfigurationPicker picker([&]() -> Passepartout::ConfigurationPickerResult {
        // Simulate timer events dispatched by ShowModal's nested event loop.
        assert(!active->Poll());
        if (cancel) active->Cancel();
        if (dismiss) return {};
        return {std::make_shared<Passepartout::FileConfigurationFiles>(
            std::vector<std::filesystem::path>{"selected.conf"}), false};
    });
    active = &picker;
    picker.Start();
    auto result = picker.Poll();
    assert(result && result->files && result->files->Count() == 1);
    assert(!picker.Poll());
    dismiss = true;
    picker.Start();
    result = picker.Poll();
    assert(result && !result->files && !result->failed);
    assert(!picker.Poll());
    dismiss = false;
    cancel = true;
    picker.Start();
    assert(!picker.Poll());
    cancel = false;
    picker.Start();
    // A new modal selection must discard an unconsumed previous result.
    picker.Start();
    assert(picker.Poll()->files);
}

void TestSelectionFailures(const std::filesystem::path &root) {
    const auto valid = root / "valid.conf";
    const auto invalid = root / "invalid.conf";
    std::ofstream(valid) << "valid";
    std::ofstream(invalid) << "invalid syntax";
    std::vector<std::size_t> visited;
    auto selected = Passepartout::CollectConfigurationFiles(5, [&](std::size_t index) {
        visited.push_back(index);
        if (index == 1) return valid;
        if (index == 3) return invalid;
        throw Passepartout::StorageException(Passepartout::StorageException::Code::Write);
    });
    assert(visited.size() == 5);
    assert(selected.paths.size() == 2 && selected.SelectionFailures() == 3);
    Passepartout::Tests::ObservableFixture session(std::make_unique<Passepartout::FileProfileRepository>(root / "selection-store"),
        [](const std::string &text, const std::string &, const std::optional<std::string> &) {
            if (text != "valid") throw Partout::PartoutError({Partout::Models::PartoutErrorCode::parsing});
            return Example(SelectedValidId);
        }, std::make_unique<Partout::Tunnel>(std::make_unique<Passepartout::FakeTunnelStrategy>()));
    Wait(session);
    session.profiles.ImportFiles(std::make_shared<Passepartout::FileConfigurationFiles>(std::move(selected)));
    Wait(session);
    auto snapshot = session.profiles.Snapshot();
    assert(snapshot.profiles.size() == 1 && snapshot.profiles.front().id == SelectedValidId);
    assert(snapshot.error_context == Passepartout::ProfileObservable::ErrorPresentationContext::import);
    assert(Passepartout::FileProfileRepository(root / "selection-store").Fetch().size() == 1);

    auto failed = Passepartout::CollectConfigurationFiles(2, [](std::size_t) -> std::filesystem::path {
        throw Passepartout::StorageException(Passepartout::StorageException::Code::Read);
    });
    session.profiles.ImportFiles(std::make_shared<Passepartout::FileConfigurationFiles>(std::move(failed)));
    Wait(session);
    assert(session.profiles.Snapshot().error_context == Passepartout::ProfileObservable::ErrorPresentationContext::import);
    assert(session.profiles.Snapshot().profiles.size() == 1);
    auto empty = Passepartout::CollectConfigurationFiles(0, [](std::size_t) -> std::filesystem::path {
        assert(false);
        return {};
    });
    std::atomic<int> notifications{0};
    const auto subscription = session.profiles.changes.Subscribe([&] { ++notifications; });
    session.profiles.ImportFiles(std::make_shared<Passepartout::FileConfigurationFiles>(std::move(empty)));
    session.profiles.changes.Unsubscribe(subscription);
    assert(notifications == 0);
}

void TestLargeSelection(const std::filesystem::path &root) {
    constexpr std::size_t count = 40;
    auto selected = Passepartout::CollectConfigurationFiles(count, [&](std::size_t index) {
        const auto path = root / ("batch-" + std::to_string(index) + ".conf");
        std::ofstream(path) << BatchProfileId(index);
        return path;
    });
    assert(selected.paths.size() == count && selected.SelectionFailures() == 0);
    Passepartout::Tests::ObservableFixture session(std::make_unique<Passepartout::FileProfileRepository>(root / "large-selection-store"),
        [](const std::string &text, const std::string &name, const std::optional<std::string> &) {
            return Example(text, name);
        }, std::make_unique<Partout::Tunnel>(std::make_unique<Passepartout::FakeTunnelStrategy>()));
    Wait(session);
    session.profiles.ImportFiles(std::make_shared<Passepartout::FileConfigurationFiles>(std::move(selected)));
    Wait(session);
    const auto snapshot = session.profiles.Snapshot();
    assert(!snapshot.failure.has_value());
    assert(snapshot.profiles.size() == count);
    const auto saved = Passepartout::FileProfileRepository(root / "large-selection-store").Fetch();
    assert(saved.size() == count);
    for (std::size_t index = 0; index < count; ++index) {
        const auto id = BatchProfileId(index);
        assert(std::any_of(saved.begin(), saved.end(), [&](const auto &profile) {
            return profile.id == id;
        }));
    }
}
class TemporaryConfigurationFiles final : public Passepartout::ConfigurationFiles {
public:
    TemporaryConfigurationFiles(const std::filesystem::path &path, std::shared_ptr<std::promise<void>> destroyed)
        : files_({path}), destroyed_(std::move(destroyed)) {}

    ~TemporaryConfigurationFiles() override {
        std::error_code error;
        std::filesystem::remove(files_.paths.front(), error);
        destroyed_->set_value();
    }

    std::size_t Count() const override {
        return files_.Count();
    }

    std::size_t SelectionFailures() const override {
        return files_.SelectionFailures();
    }

    Passepartout::ConfigurationSource Read(std::size_t index) const override {
        return files_.Read(index);
    }

    void Cancel() const noexcept override {
        files_.Cancel();
    }
private:
    Passepartout::FileConfigurationFiles files_;
    std::shared_ptr<std::promise<void>> destroyed_;
};
void TestSelectedFiles(const std::filesystem::path &root, bool fail) {
    const auto input = root / "selected.conf";
    std::ofstream(input) << "selected configuration";
    auto gate = std::make_shared<Gate>();
    auto entered = gate->entered.get_future();
    auto destroyed = std::make_shared<std::promise<void>>();
    auto cleanup = destroyed->get_future();
    Passepartout::Tests::ObservableFixture session(std::make_unique<Passepartout::FileProfileRepository>(root / "store"),
        [gate, fail](const std::string &text, const std::string &name, const std::optional<std::string> &) {
            assert(text == "selected configuration");
            assert(name == "selected");
            gate->entered.set_value();
            gate->release.get_future().wait();
            if (fail) throw Partout::PartoutError({Partout::Models::PartoutErrorCode::parsing});
            return Example();
        }, std::make_unique<Partout::Tunnel>(std::make_unique<Passepartout::FakeTunnelStrategy>()));
    Wait(session);
    auto &observable = session.profiles;
    auto files = std::make_shared<TemporaryConfigurationFiles>(input, destroyed);
    std::weak_ptr<const Passepartout::ConfigurationFiles> lifetime = files;
    observable.ImportFiles(files);
    files.reset();
    assert(entered.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    assert(!lifetime.expired());
    assert(std::filesystem::exists(input));
    gate->release.set_value();
    Wait(session);
    assert(cleanup.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    assert(lifetime.expired());
    assert(!std::filesystem::exists(input));
    assert(session.profiles.Snapshot().failure.has_value() == fail);
    assert(session.profiles.Snapshot().profiles.size() == (fail ? 0 : 1));
    observable.ClearOperationError();
    std::atomic<int> notifications{0};
    const auto subscription = observable.changes.Subscribe([&] { ++notifications; });
    observable.ImportFiles(nullptr);
    observable.ImportFiles(std::make_shared<Passepartout::FileConfigurationFiles>(std::vector<std::filesystem::path>{}));
    observable.changes.Unsubscribe(subscription);
    assert(notifications == 0);
    observable.ImportFailed();
    Wait(session);
    assert(observable.Snapshot().failure.has_value());
    assert(observable.Snapshot().error_context == Passepartout::ProfileObservable::ErrorPresentationContext::import);
}
void TestTypedErrors(const std::filesystem::path &root) {
    using namespace Passepartout;
    using Code = Partout::Models::PartoutErrorCode;
    const auto normalize = [](const auto &error) {
        return AppError::FromException(std::make_exception_ptr(error));
    };
    assert(normalize(AppError(Models::AppErrorCode::binaryFile)).Code().value == Models::AppErrorCode::binaryFile);
    for (const auto &[domain, expected] : std::vector<std::pair<ProfileException::Code, Models::AppErrorCode::eAppErrorCode>>{
        {ProfileException::Code::BinaryConfiguration, Models::AppErrorCode::binaryFile},
        {ProfileException::Code::EmptyName, Models::AppErrorCode::emptyProfileName},
        {ProfileException::Code::InvalidId, Models::AppErrorCode::invalidField},
        {ProfileException::Code::NotFound, Models::AppErrorCode::notFound}
    }) {
        const auto cause = std::make_exception_ptr(ProfileException(domain));
        const auto error = AppError::FromException(cause);
        assert(error.Code().value == expected && error.Cause() == cause);
    }
    try {
        Tunnels::Info({Partout::Models::TunnelSnapshot{}});
        assert(false);
    } catch (const TunnelException &error) {
        assert(error.code == TunnelException::Code::InvalidStatus);
        assert(AppError::FromCurrentException().Code().value == Models::AppErrorCode::unexpectedResponse);
    }
    using ManagerCode = ProfileManagerException::Code;
    for (const auto &[domain, expected] : std::vector<std::pair<ManagerCode, Models::AppErrorCode::eAppErrorCode>>{
        {ManagerCode::NotFound, Models::AppErrorCode::notFound},
        {ManagerCode::AlreadyImported, Models::AppErrorCode::importError},
        {ManagerCode::ExistingProfileName, Models::AppErrorCode::existingProfileName},
        {ManagerCode::NotLoaded, Models::AppErrorCode::importError},
        {ManagerCode::Changed, Models::AppErrorCode::invalidField}
    }) {
        const auto error = normalize(ProfileManagerException(domain, "PRIVATE_SECRET"));
        assert(error.Code().value == expected && error.DiagnosticCode().find("PRIVATE_SECRET") == std::string::npos);
    }
    const auto native_cause = std::make_exception_ptr(std::runtime_error("PRIVATE_SECRET"));
    for (const auto &[domain, expected] : std::vector<std::pair<HttpClientException::Code, Models::AppErrorCode::eAppErrorCode>>{
        {HttpClientException::Code::PermissionDenied, Models::AppErrorCode::permissionDenied},
        {HttpClientException::Code::RateLimit, Models::AppErrorCode::rateLimit},
        {HttpClientException::Code::RequestFailed, Models::AppErrorCode::urlRequestFailed},
        {HttpClientException::Code::Unavailable, Models::AppErrorCode::urlRequestUnavailable},
        {HttpClientException::Code::UnexpectedResponse, Models::AppErrorCode::unexpectedResponse},
        {HttpClientException::Code::Timeout, Models::AppErrorCode::timeout}
    }) {
        const auto cause = std::make_exception_ptr(HttpClientException(domain, native_cause));
        const auto error = AppError::FromException(cause);
        assert(error.Code().value == expected && error.Cause() == cause);
        assert(error.DiagnosticCode().find("PRIVATE_SECRET") == std::string::npos);
        assert(!error.IsCancellation());
    }
    using StorageCode = StorageException::Code;
    using AppCode = Models::AppErrorCode;
    for (const auto &[domain, expected] : std::vector<std::pair<StorageCode, AppCode::eAppErrorCode>>{
        {StorageCode::Read, AppCode::ioFailure}, {StorageCode::Write, AppCode::ioFailure},
        {StorageCode::Missing, AppCode::notFound}, {StorageCode::Encoding, AppCode::encoding},
        {StorageCode::Binary, AppCode::encoding}, {StorageCode::InvalidFile, AppCode::invalidField},
        {StorageCode::Empty, AppCode::invalidField}, {StorageCode::TooLarge, AppCode::invalidField},
        {StorageCode::InvalidIdentity, AppCode::invalidField}
    }) {
        const auto cause = std::make_exception_ptr(StorageException(domain, {}, native_cause));
        const auto error = AppError::FromException(cause);
        assert(error.Code().value == expected && error.Cause() == cause);
        assert(AppError::ParseCode(error.DiagnosticCode()) == error.Code());
        assert(error.DiagnosticCode().find("PRIVATE_SECRET") == std::string::npos);
    }
    assert(normalize(StorageException(StorageCode::Write, std::make_error_code(std::errc::permission_denied)))
        .Code().value == AppCode::permissionDenied);
    assert(normalize(StorageException(StorageCode::Read, std::make_error_code(std::errc::timed_out)))
        .Code().value == AppCode::timeout);
    assert(normalize(std::filesystem::filesystem_error("PRIVATE_SECRET", std::make_error_code(std::errc::no_space_on_device)))
        .DiagnosticCode() == "App.ioFailure");
    const auto missing = root / "missing-dir" / "PRIVATE_SECRET";
    try {
        Files::ReadText(missing);
        assert(false);
    } catch (...) {
        assert(AppError::FromCurrentException().DiagnosticCode() == "App.notFound");
    }
    try {
        AtomicFile::Write(missing, "text");
        assert(false);
    } catch (...) {
        assert(AppError::FromCurrentException().DiagnosticCode() == "App.notFound");
    }
    // A transient failure must never look like corrupted data to index recovery.
    const auto allocation = std::make_exception_ptr(std::bad_alloc{});
    try {
        Storage::WithCodec([&] { std::rethrow_exception(allocation); });
        assert(false);
    } catch (const std::bad_alloc &) {
        // Propagated unchanged.
    }
    const auto corrupt = root / "invalid-preferences.json";
    std::ofstream(corrupt) << "PRIVATE_SECRET";
    try {
        FilePreferencesRepository(corrupt).Fetch();
        assert(false);
    } catch (const StorageException &error) {
        assert(error.reason && AppError::FromCurrentException().DiagnosticCode() == "App.encoding");
    }
    const auto denied = Partout::PartoutError::FromException(
        std::make_exception_ptr(std::system_error(std::make_error_code(std::errc::permission_denied)))
    );
    assert(normalize(denied).Code().value == Models::AppErrorCode::partout);
    assert(normalize(denied).PartoutError()->reason == denied.reason);
    assert(normalize(Partout::PartoutError({Code::timeout})).Code().value == Models::AppErrorCode::partout);
    assert(normalize(Partout::PartoutError({Code::operationCancelled})).IsCancellation());
    const auto unknown = normalize(std::runtime_error("PRIVATE_SECRET"));
    assert(unknown.Code().value == Models::AppErrorCode::other && unknown.Cause());
    assert(unknown.DiagnosticCode().find("PRIVATE_SECRET") == std::string::npos);

    Tests::ObservableFixture session(std::make_unique<FileProfileRepository>(root / "typed-errors"),
        [](const std::string &text, const std::string &name, const std::optional<std::string> &passphrase) {
            if (text == "encrypted" && passphrase != "correct") {
                Partout::Models::ParseErrorInfo info;
                info.recognizedType = Partout::Models::ModuleType{Partout::Models::ModuleType::OpenVPN};
                info.subCode = passphrase ? "unableToDecrypt" : "passphraseRequired";
                info.line = "PRIVATE_SECRET";
                throw Partout::PartoutError({Code::parsing}, info);
            }
            if (text == "bad") throw Partout::PartoutError({Code::timeout});
            if (text == "cancel") throw Partout::PartoutError({Code::operationCancelled});
            return Example(name == "good" ? GoodId : EncryptedId, name);
        }, std::make_unique<Partout::Tunnel>(std::make_unique<FakeTunnelStrategy>()));
    Wait(session);
    session.profiles.ImportFiles(std::make_shared<MemoryConfigurationFiles>(
        std::vector<ConfigurationSource>{{"good", "valid"}, {"encrypted", "encrypted"}, {"bad", "bad"}}, 1));
    Wait(session);
    auto state = session.profiles.Snapshot();
    assert(state.profiles.size() == 1 && state.passphrase_source_name == "encrypted");
    assert(state.failure && state.failure->Code().value == Models::AppErrorCode::importError);
    bool caught_batch = false;
    try {
        std::rethrow_exception(state.failure->Cause());
    } catch (const ProfileImportException &batch) {
        caught_batch = true;
        assert(batch.Failures().size() == 2);
        assert(batch.Failures().back().Code().value == Models::AppErrorCode::partout);
        assert(batch.Failures().back().PartoutError()->Code().value == Code::timeout);
    }
    assert(caught_batch);
    session.profiles.ClearOperationError();
    session.profiles.SubmitPassphrase("wrong");
    Wait(session);
    assert(session.profiles.Snapshot().passphrase_source_name == "encrypted");
    assert(!session.profiles.Snapshot().failure);
    session.profiles.SubmitPassphrase("correct");
    Wait(session);
    assert(!session.profiles.Snapshot().passphrase_source_name && session.profiles.Snapshot().profiles.size() == 2);
    session.profiles.ImportFiles(std::make_shared<MemoryConfigurationFiles>(
        std::vector<ConfigurationSource>{{"cancel-prompt", "encrypted"}}));
    Wait(session);
    session.profiles.CancelPassphrase();
    assert(!session.profiles.Snapshot().passphrase_source_name && !session.profiles.Snapshot().failure);
    session.profiles.ImportFiles(std::make_shared<MemoryConfigurationFiles>(
        std::vector<ConfigurationSource>{{"cancel-operation", "cancel"}}));
    Wait(session);
    assert(!session.profiles.Snapshot().failure && !session.profiles.Snapshot().busy);
    session.tunnel.Cancel();
    session.tunnel.Connect(Example("canceled-connect"));
    Wait(session);
    assert(!session.tunnel.Snapshot().errors.failure.has_value() && !session.tunnel.Snapshot().busy);
    auto editor = session.profiles.CreateEditor(GoodId);
    editor->Rename("Changed");
    assert(editor->BeginSave());
    editor->FinishSave(normalize(Partout::PartoutError({Code::timeout})));
    assert(editor->Snapshot().failure->Code().value == Models::AppErrorCode::partout);
    editor->ClearOperationError();
    assert(!editor->Snapshot().failure && editor->CanSave());
}
}

using namespace Passepartout;
void CheckSuppressionPersistence(const std::filesystem::path &root) {
    using namespace Passepartout;
    using namespace Partout::Models;
    auto original = Example(SuppressionId, "Preserve settings");
    original.modules.clear();
    TaggedModuleIp ip{}; ip.value.id = "ip";
    TaggedModuleDns dns{}; dns.value.id = "dns";
    TaggedModuleHTTPProxy proxy{}; proxy.value.id = "proxy";
    TaggedModuleOnDemand on_demand{}; on_demand.value.id = "on-demand";
    on_demand.value.policy.value = OnDemandModulePolicy::including;
    on_demand.value.withSSIDs = {{"Home", true}};
    TaggedModuleOpenVpn vpn{}; vpn.value.id = "vpn";
    vpn.value.credentials.emplace();
    vpn.value.credentials->username = "user";
    vpn.value.credentials->password = "base-password";
    vpn.value.credentials->otpMethod.value = OpenVpnCredentialsOTPMethod::append;
    vpn.value.credentials->otp = "123456";
    original.modules = {ip, dns, proxy, on_demand, vpn};
    original.activeModulesIds = {"ip", "dns", "proxy", "on-demand", "vpn"};
    const auto directory = root / "suppression";
    const auto saved = directory / "profiles";
    FileProfileRepository(saved).Save(original);
    const auto assert_persisted = [&] {
        assert(FileProfileRepository(saved).Fetch() == std::vector<Profile>{original});
    };
    const auto assert_connection = [&](const PersistedTunnel &backend) {
        const auto &connection = backend.connection;
        assert(connection.modules.size() == 1);
        assert(connection.activeModulesIds == std::vector<std::string>{"vpn"});
        const auto &credentials = *std::get<TaggedModuleOpenVpn>(connection.modules.front()).value.credentials;
        assert(credentials.otpMethod.value == OpenVpnCredentialsOTPMethod::none);
        assert(!credentials.otp && credentials.password == "base-password");
    };
    {
        auto strategy = std::make_unique<PersistedTunnel>(saved);
        auto *backend = strategy.get();
        Tests::ObservableFixture session(std::make_unique<FileProfileRepository>(saved),
            [](const auto &, const auto &, const auto &) { return Example(); },
            std::make_unique<Partout::Tunnel>(std::move(strategy)));
        Wait(session);
        session.tunnel.Connect(session.profile_manager.Find(original.id));
        Wait(session);
        assert(!session.tunnel.Snapshot().errors.failure);
        assert_connection(*backend);
        assert_persisted();
        session.tunnel.Disconnect(original.id);
        Wait(session);
        assert_persisted();
    }
    // OS-driven restoration reads the saved file without another app Save.
    AtomicFile::Write(saved / "index.json", "invalid index");
    const auto other = saved / "objects" / (SecondId + ".json");
    AtomicFile::Write(other, "invalid profile");
    PersistedTunnel restored(saved);
    restored.Connect(original.id);
    assert_connection(restored);
    assert(Files::ReadText(saved / "index.json") == "invalid index");
    AtomicFile::Write(other, original.ToJson().Encode());
    Rejects([&] { FileProfileRepository::Fetch(saved, SecondId); });
    assert(FileProfileRepository::Fetch(saved, original.id) == original);
}

int main() {
    Passepartout::Tests::MainThreadQueue main_thread;
#ifdef _MSC_VER
    _set_error_mode(_OUT_TO_STDERR);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    TestMainThreadDelivery();
    TestModalPicker();
    TestRemovalObservation();
    {
        auto strategy = std::make_unique<ControlledTunnel>();
        auto *control = strategy.get();
        control->fake.Save(Example("broken"));
        control->observation_errors.emplace("broken", Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure}));
        Partout::Tunnel manager(std::move(strategy));
        manager.Connect(Example("healthy"));
        assert((control->events == std::vector<std::string>{"save:healthy", "connect:healthy"}));
        assert(manager.Fetch().at(0).status.value == Partout::Models::TunnelStatus::active);
        assert(manager.ObservationErrors().count("broken") == 1);
        Rejects([&] { manager.Connect(Example("broken")); });
        assert(control->events.size() == 2);
    }
    auto constants = Constants::Load();
    assert(constants.containers.local == "Local");
    assert(Profiles::Directory("root", constants) == std::filesystem::path("root/local"));
    constants.containers.local = "Testing";
    assert(Profiles::Directory("root", constants) == std::filesystem::path("root/testing"));
    constants.containers.local = "../outside";
    Rejects([&] { Profiles::Directory("root", constants); });
    const auto imported = ImportProfile(
        "[Interface]\n"
        "PrivateKey = 4hBza7JtPKZFKwqtEmDR0iZyru1kqpQta/DRduMbHQw=\n"
        "Address = 10.0.0.2/32\n"
        "[Peer]\n"
        "PublicKey = muwialz9E36nXp9qgbGIxwMrH+5Ovr8d7cutH8JHdvE=\n"
        "AllowedIPs = 0.0.0.0/0\n"
        "Endpoint = wg.example.com:51820\n",
        "Imported WireGuard"
    );
    assert(imported.name == "Imported WireGuard");
    assert(!imported.modules.empty());
    for (const auto *invalid : {"", "not a configuration", "{}"}) {
        try {
            ImportProfile(invalid, "Invalid");
            assert(false);
        } catch (const std::runtime_error &error) {
            assert(std::string(error.what()) == "Partout operation failed");
        }
    }
    const auto root = std::filesystem::temp_directory_path() /
        ("passepartout-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    try {
        const auto file = root / "text.conf";
        std::ofstream(file, std::ios::binary) << "text";
        assert(Files::ReadText(file, 4) == "text");
        Rejects([&] { Files::ReadText(file, 3); });
        Rejects([&] { Files::ReadText(root); });
        std::ofstream(file, std::ios::binary).close();
        Rejects([&] { Files::ReadText(file); });
        std::ofstream(file, std::ios::binary) << "a" << '\0' << "b";
        try {
            ConfigurationSource::FromFile(file);
            assert(false);
        } catch (const ProfileException &error) {
            assert(error.code == ProfileException::Code::BinaryConfiguration);
            assert(AppError::FromCurrentException().Code().value == Models::AppErrorCode::binaryFile);
        }
        try {
            FilePreferencesRepository(file).Fetch();
            assert(false);
        } catch (const StorageException &error) {
            assert(error.code == StorageException::Code::Binary);
            assert(AppError::FromCurrentException().Code().value == Models::AppErrorCode::encoding);
        }
        CheckSuppressionPersistence(root);
        TestTypedErrors(root);
        TestProfileEvents(root);
        TestRestartAfterRename(root);
        TestRegistrationRecovery(root);
#ifdef _WIN32
        assert(Profiles::NamesEqual("München", "MÜNCHEN"));
#endif
        TestRenamedHandover(root, false);
        TestRenamedHandover(root, true);
        TestRenamedHandover(root, true, true);
        TestRemovalTargets(root);
        TestPendingActivation(root);
        TestShutdown(root);
        TestObservableOrdering(root);
        TestIndependentObservableState(root);
        TestStateNotifications(root);
        TestObservationAfterOperationFailure(root);
        const auto selection_root = root / "selection";
        std::filesystem::create_directories(selection_root);
        TestSelectionFailures(selection_root);
        TestLargeSelection(selection_root);
        for (const auto fail : {false, true}) {
            const auto selected = root / (fail ? "selected-failure" : "selected-success");
            std::filesystem::create_directories(selected);
            TestSelectedFiles(selected, fail);
        }
        const auto storage_root = root / "layout";
        FileProfileRepository storage(storage_root);
        assert(storage.Fetch().empty());
        assert(Partout::Json::Parse(Files::ReadText(storage_root / "index.json")).At("version") == 1);
        auto earlier = Example(EarlierId, "ALPHA");
        earlier.userInfo = {{"lastUpdate", 1}, {"fingerprint", "first"}};
        auto later = Example(LaterId, "alpha");
        later.userInfo = {{"lastUpdate", "2"}, {"fingerprint", "second"}};
        storage.Save(Example(ZuluId, "Zulu"));
        storage.Save(earlier);
        storage.Save(later);
        assert(std::filesystem::exists(storage_root / "objects" / (LaterId + ".json")));
        assert(storage.Fetch().at(0).id == LaterId);
        assert(FileProfileRepository::Fetch(storage_root, EarlierId) == earlier);
        Rejects([&] { FileProfileRepository::Fetch(storage_root, "../index"); });
        Rejects([&] { FileProfileRepository::Fetch(storage_root, TestId); });
        auto index = Partout::Json::Parse(Files::ReadText(storage_root / "index.json"));
        assert(index.At("profiles").Elements().at(0).At("fingerprint") == "second");
        assert(index.At("profiles").Elements().at(0).At("lastUpdate") == "2");
        // A valid index defines fetch order, as on Android.
        auto entries = index.At("profiles").Elements();
        std::reverse(entries.begin(), entries.end());
        index.Set("profiles", entries);
        std::ofstream(storage_root / "index.json") << index.Encode();
        assert(storage.Fetch().at(0).id == ZuluId);
        // Interrupted index writes and missing indexes recover from objects.
        std::ofstream(storage_root / "index.json") << "broken index";
        assert(storage.Fetch().at(0).id == LaterId);
        std::filesystem::remove(storage_root / "index.json");
        assert(storage.Fetch().size() == 3);
        std::ofstream(storage_root / "objects" / (UnindexedId + ".json")) << Example(UnindexedId, "Beta").ToJson().Encode();
        assert(storage.Fetch().size() == 4);
        // Missing indexed objects must not be silently treated as deletion.
        std::filesystem::remove(storage_root / "objects" / (UnindexedId + ".json"));
        Rejects([&] { storage.Fetch(); });
        storage.Remove(UnindexedId);
        assert(storage.Fetch().size() == 3);
        storage.Remove(LaterId);
        assert(FileProfileRepository(storage_root).Fetch().size() == 2);
        Profiles::Validate(Example("safe-id"));
        const std::vector<std::string> invalid_ids{
            "safe-id", "abcdef01-2345-4678-9abc-00000000000g", "abcdef01_2345-4678-9abc-000000000001",
            TestId + '\0', "{" + TestId + "}", "../escape"
        };
        for (const auto &invalid : invalid_ids) {
            Rejects([&] { storage.Save(Example(invalid)); });
            Rejects([&] { storage.Remove(invalid); });
        }
        storage.Save(Example(TestId, "CON"));
        const auto stored = storage.Fetch();
        assert(std::any_of(stored.begin(), stored.end(), [](const auto &profile) {
            return profile.id == TestId && profile.name == "CON";
        }));
        FileProfileRepository repository(root / "profiles");
        auto p = Example();
        repository.Save(p);
        assert(repository.Fetch().at(0).name == "Example");
        p.name = "Updated";
        repository.Save(p);
        assert(repository.Fetch().size() == 1);
        assert(repository.Fetch().at(0).name == "Updated");
        Rejects([&] {
            repository.Save(Example("../escape"));
        });
        Rejects([&] {
            repository.Remove("../escape");
        });
        // Corruption must be reported and preserved, not treated as an empty store.
        const auto damaged = root / "profiles/objects/broken.json";
        std::ofstream(damaged) << "secret invalid configuration";
        Rejects([&] {
            repository.Fetch();
        });
        assert(std::filesystem::exists(damaged));
        std::filesystem::remove(damaged);

        const auto config = root / std::filesystem::u8path("名前 with spaces.conf");
        std::ofstream(config) << "test configuration";
        auto importer = [](const std::string &text, const std::string &name, const std::optional<std::string> &) {
            assert(text == "test configuration" || text == "another configuration");
            return Example(text == "test configuration" ? ImportedId : BatchId, name);
        };
        ProfileManager manager(std::make_unique<FileProfileRepository>(root / "profiles"), importer);
        Rejects([&] {
            manager.Import(config);
        });
        manager.Load();
        manager.Import(config);
        assert(manager.Find(ImportedId).name == "名前 with spaces");
        try {
            manager.ImportText("another configuration", manager.Find(ImportedId).name);
            assert(false);
        } catch (const ProfileManagerException &error) {
            assert(error.code == ProfileManagerException::Code::ExistingProfileName);
        }
        assert(FileProfileRepository(root / "profiles").Fetch().size() == 2);
        Rejects([&] {
            manager.Import(config);
        });
        assert(manager.Profiles().size() == 2);
        {
            auto repository = std::make_unique<FailingImportRepository>();
            auto *storage = repository.get();
            ProfileManager manager(std::move(repository), importer);
            manager.Load();
            Rejects([&] { manager.Import(config); });
            assert(manager.Profiles().empty());
            // A partial storage write remains authoritative when reloaded; no native rollback is involved.
            assert(storage->stored.size() == 1);
            manager.Load();
            assert(manager.Profiles().size() == 1);
        }

        auto controlled = std::make_unique<ControlledTunnel>();
        auto *strategy = controlled.get();
        Partout::Tunnel tunnel(std::move(controlled));
        tunnel.Connect(p);
        assert(tunnel.Fetch().at(0).status.value == Partout::Models::TunnelStatus::active);
        tunnel.Connect(Example("second"));
        assert(strategy->fake.Fetch().at(0).status.value == Partout::Models::TunnelStatus::inactive);
        assert(strategy->fake.Fetch().at(1).status.value == Partout::Models::TunnelStatus::active);
        assert((strategy->events == std::vector<std::string>{"save:" + p.id, "connect:" + p.id,
            "disconnect:" + p.id, "save:second", "connect:second"}));
        tunnel.Connect(p);
        tunnel.Remove("second");
        strategy->delayed_disconnect = true;
        tunnel.Remove(p.id);
        assert(tunnel.Fetch().size() == 1);
        strategy->fake.SetStatus(p.id, Partout::Models::TunnelStatus::inactive);
        tunnel.Advance();
        assert(tunnel.Fetch().empty());

        // Handover waits for observed deactivation, and a new accepted target replaces the old one.
        auto handover_backend = std::make_unique<ControlledTunnel>();
        auto *handover_strategy = handover_backend.get();
        handover_strategy->fake.Save(p);
        for (const auto *id : {"latest", "next", "failed", "cancelled", "connection-failure"})
            handover_strategy->fake.Save(Example(id));
        handover_strategy->fake.Connect(p.id);
        handover_strategy->delayed_disconnect = true;
        Partout::Tunnel handover(std::move(handover_backend));
        handover.Connect(Example("next"));
        handover.Advance();
        assert(handover_strategy->events == std::vector<std::string>{"disconnect:" + p.id});
        handover.Connect(Example("latest"));
        handover_strategy->fake.SetStatus(p.id, Partout::Models::TunnelStatus::inactive);
        handover.Advance();
        assert((handover_strategy->events == std::vector<std::string>{"disconnect:" + p.id, "save:latest", "connect:latest"}));
        handover_strategy->fail_disconnect = true;
        Rejects([&] { handover.Connect(Example("failed")); });
        assert(handover_strategy->fake.Fetch().at(1).status.value == Partout::Models::TunnelStatus::active);
        handover_strategy->fail_disconnect = false;
        handover.Connect(Example("cancelled"));
        handover.Disconnect("cancelled");
        handover_strategy->fake.SetStatus("latest", Partout::Models::TunnelStatus::inactive);
        handover_strategy->fake.SetStatus("cancelled", Partout::Models::TunnelStatus::inactive);
        handover.Advance();
        assert(handover_strategy->fake.Fetch().size() == 6);
        handover_strategy->fail_connect = true;
        Rejects([&] { handover.Connect(Example("connection-failure")); });
        for (const auto &state : handover.Fetch()) assert(state.status.value == Partout::Models::TunnelStatus::inactive);

        auto activation_backend = std::make_unique<ControlledTunnel>();
        auto *activation_strategy = activation_backend.get();
        activation_strategy->delayed_connect = true;
        Partout::Tunnel activation(std::move(activation_backend));
        activation.Save(Example("activation"));
        activation.Connect(Example("activation"));
        activation.Advance();
        activation_strategy->fake.SetStatus("activation", Partout::Models::TunnelStatus::active);
        activation.Advance();
        activation_strategy->fake.Disconnect("activation");
        activation.Connect(Example("activation"));
        activation_strategy->fake.Disconnect("activation");
        Rejects([&] { activation.Advance(); });

        auto timeout_backend = std::make_unique<ControlledTunnel>();
        timeout_backend->fake.Save(p);
        timeout_backend->fake.Save(Example("timeout"));
        timeout_backend->fake.Connect(p.id);
        timeout_backend->delayed_disconnect = true;
        Partout::Tunnel timeout(std::move(timeout_backend), std::chrono::milliseconds(0));
        Rejects([&] { timeout.Connect(Example("timeout")); });

        // Polling does not show activity; foreground work and observed transitions do.
        TunnelObservable::State activity;
        assert(activity.CanAcceptInput());
        activity.busy = true;
        assert(!activity.CanAcceptInput());
        assert(activity.HasActivity());
        activity.busy = false;
        activity.pending_profile = "next";
        assert(!activity.CanAcceptInput());
        assert(activity.HasActivity());
        activity.pending_profile.reset();
        assert(activity.CanAcceptInput());
        Models::AppTunnelInfo transition{};
        transition.status.value = Status::connecting;
        activity.tunnels.push_back(transition);
        activity.available = true;
        assert(activity.HasActivity());
        activity.tunnels[0].status.value = Status::disconnecting;
        assert(activity.HasActivity());
        activity.tunnels[0].status.value = Status::connected;
        assert(!activity.HasActivity());

        auto failed = std::make_unique<ControlledTunnel>();
        auto *session_strategy = failed.get();
        failed->fail_connect = true;
        Tests::ObservableFixture session(std::make_unique<FileProfileRepository>(root / "profiles"), importer, std::make_unique<Partout::Tunnel>(std::move(failed)));
        Wait(session);
        assert(session.profiles.Snapshot().loaded);
        assert(session.profiles.Snapshot().profiles.size() == 2);
        assert(session.profiles.Snapshot().profiles.at(0).primaryModuleType->value == Partout::Models::ModuleType::Provider);
        session.tunnel.Connect(Example(p.id));
        Wait(session);
        assert(session.tunnel.Snapshot().errors.failure.has_value());
        assert(session.tunnel.Snapshot().tunnels.at(0).status.value == Status::disconnected);
        session.ClearOperationErrors();
        // Failed files do not prevent the rest of a batch being processed.
        const auto another = root / "another.conf";
        std::ofstream(another) << "another configuration";
        {
            auto backend = std::make_unique<ControlledTunnel>();
            auto *registration = backend.get();
            Tests::ObservableFixture imported(std::make_unique<FileProfileRepository>(root / "registration"), importer, std::make_unique<Partout::Tunnel>(std::move(backend)));
            Wait(imported);
            // Import persists independently of an active native registration.
            registration->fake.Save(Example(ImportedId));
            registration->fake.Connect(ImportedId);
            imported.profiles.Import({config});
            Wait(imported);
            assert(!imported.profiles.Snapshot().failure.has_value());
            assert(imported.profiles.Snapshot().profiles.size() == 1);
            assert(registration->events.empty() && registration->removal_attempts == 0);
            assert(registration->fake.Fetch().front().status.value == Partout::Models::TunnelStatus::active);
            registration->fake.Disconnect(ImportedId);
            imported.tunnel.Refresh();
            Wait(imported);
            assert(!imported.profiles.Snapshot().failure.has_value());
            assert((registration->events == std::vector<std::string>{"save:" + ImportedId}));
            assert(imported.tunnel.Snapshot().tunnels.size() == 1);
            imported.tunnel.Connect(Example(ImportedId));
            Wait(imported);
            assert((registration->events == std::vector<std::string>{"save:" + ImportedId, "save:" + ImportedId, "connect:" + ImportedId}));
            registration->fail_save = true;
            imported.profiles.Import({another});
            Wait(imported);
            assert(!imported.profiles.Snapshot().failure.has_value());
            assert(imported.tunnel.Snapshot().errors.failure.has_value());
            imported.tunnel.Connect(Example(BatchId));
            Wait(imported);
            assert(imported.tunnel.Snapshot().errors.failure.has_value());
            assert(FileProfileRepository(root / "registration").Fetch().size() == 2);
            assert(imported.profiles.Snapshot().profiles.size() == 2);
            registration->fail_save = false;
            imported.tunnel.Connect(Example(BatchId));
            Wait(imported);
            assert(!imported.profiles.Snapshot().failure.has_value());
            assert(imported.tunnel.Snapshot().tunnels.size() == 2);
            assert(std::count(registration->events.begin(), registration->events.end(), "save:" + ImportedId) == 2);
            assert(std::count(registration->events.begin(), registration->events.end(), "save:" + BatchId) == 3);
        }
        // Native observation failures must not prevent local imports.
        auto unavailable = std::make_unique<ControlledTunnel>();
        auto *unavailable_strategy = unavailable.get();
        unavailable->fail_fetch = true;
        Tests::ObservableFixture offline(std::make_unique<FileProfileRepository>(root / "offline"), importer, std::make_unique<Partout::Tunnel>(std::move(unavailable)));
        Wait(offline);
        // A transient startup observation failure is not a failed user action.
        assert(offline.profiles.Snapshot().loaded);
        assert(!offline.profiles.Snapshot().failure.has_value());
        assert(!offline.tunnel.Snapshot().available);
        unavailable_strategy->fail_fetch = false;
        offline.tunnel.Refresh();
        Wait(offline);
        assert(!offline.profiles.Snapshot().failure.has_value());
        assert(offline.tunnel.Snapshot().available);
        unavailable_strategy->fail_fetch = true;
        offline.profiles.Import({another});
        Wait(offline);
        assert(offline.tunnel.Snapshot().errors.failure);
        offline.tunnel.ClearOperationError();
        for (int i = 0; i < 2; ++i) {
            offline.tunnel.Refresh();
            Wait(offline);
            assert(!offline.tunnel.Snapshot().errors.failure);
        }
        assert(!offline.profiles.Snapshot().failure.has_value());
        assert(!offline.tunnel.Snapshot().available);
        assert(offline.profiles.Snapshot().profiles.size() == 1);
        assert(FileProfileRepository(root / "offline").Fetch().size() == 1);
        unavailable_strategy->fail_fetch = false;
        offline.tunnel.Refresh();
        Wait(offline);
        assert((unavailable_strategy->events == std::vector<std::string>{"save:" + BatchId}));
        assert(!offline.profiles.Snapshot().failure.has_value());
        assert(offline.profiles.Snapshot().profiles.size() == 1);
        unavailable_strategy->fail_fetch = true;
        offline.profiles.Import({root / "missing.conf"});
        Wait(offline);
        assert(offline.profiles.Snapshot().failure.has_value());
        assert(offline.profiles.Snapshot().error_context == Passepartout::ProfileObservable::ErrorPresentationContext::import);
        offline.profiles.Remove({BatchId});
        Wait(offline);
        assert(!offline.profiles.Snapshot().failure.has_value());
        assert(offline.profiles.Snapshot().profiles.empty());
        assert(FileProfileRepository(root / "offline").Fetch().empty());
        // Refresh observes registrations without reconciling them against local storage.
        unavailable_strategy->fake.Save(Example(BatchId));
        offline.ClearOperationErrors();
        unavailable_strategy->fail_fetch = false;
        offline.tunnel.Refresh();
        Wait(offline);
        assert(offline.tunnel.Snapshot().available);
        assert(offline.tunnel.Snapshot().tunnels.size() == 1);
        // Startup observes registrations left by a previous process.
        auto orphaned = std::make_unique<ControlledTunnel>();
        orphaned->fake.Save(Example("orphaned"));
        Tests::ObservableFixture restarted(std::make_unique<FileProfileRepository>(root / "offline"), importer, std::make_unique<Partout::Tunnel>(std::move(orphaned)));
        Wait(restarted);
        // A registration without a local profile is left alone.
        assert(restarted.tunnel.Snapshot().tunnels.size() == 1);
        // Failed local loading is not evidence that all profiles were deleted.
        auto corrupt_repository = std::make_unique<FileProfileRepository>(root / "corrupt");
        std::ofstream(root / "corrupt" / "objects" / "broken.json") << "invalid";
        auto retained = std::make_unique<ControlledTunnel>();
        retained->fake.Save(Example("retained"));
        Tests::ObservableFixture corrupt(std::move(corrupt_repository), importer, std::make_unique<Partout::Tunnel>(std::move(retained)));
        Wait(corrupt);
        assert(!corrupt.profiles.Snapshot().loaded);
        assert(corrupt.profiles.Snapshot().failure.has_value());
        assert(corrupt.tunnel.Snapshot().tunnels.size() == 1);
        session.profiles.Import({root / "missing.conf", another});
        Wait(session);
        assert(session.profiles.Snapshot().failure.has_value());
        assert(session.profiles.Snapshot().error_context == Passepartout::ProfileObservable::ErrorPresentationContext::import);
        assert(session.profiles.Snapshot().profiles.size() == 3);
        session.profiles.Remove({ImportedId, BatchId});
        Wait(session);
        assert(session.profiles.Snapshot().profiles.size() == 1);
        FileProfileRepository reopened(root / "profiles");
        assert(reopened.Fetch().size() == 1);
        assert(reopened.Fetch().at(0).id == p.id);

        // Per-profile observation errors remain distinct from action failures.
        session_strategy->fake.Save(Example("broken-orphan"));
        session_strategy->observation_errors.emplace("broken-orphan", Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure}));
        session_strategy->observation_errors.emplace(p.id, Partout::PartoutError({Partout::Models::PartoutErrorCode::ioFailure}));
        session.tunnel.Refresh();
        Wait(session);
        assert(session.tunnel.Snapshot().available);
        assert(session.tunnel.Snapshot().errors.unobservable_profiles.size() == 2);
        session_strategy->observation_errors.erase(p.id);
        session.tunnel.Refresh();
        Wait(session);
        assert(session.tunnel.Snapshot().errors.unobservable_profiles.size() == 1);
        const auto retained_registrations = session_strategy->fake.Fetch();
        assert(std::any_of(retained_registrations.begin(), retained_registrations.end(), [](const auto &info) {
            return info.id == "broken-orphan";
        }));
        session_strategy->fail_connect = false;
        session.tunnel.Connect(p);
        Wait(session);
        session.tunnel.Disconnect(p.id);
        Wait(session);
        session_strategy->fail_connect = true;
        session.tunnel.Connect(p);
        Wait(session);
        assert(session.tunnel.Snapshot().errors.failure.has_value());
        session.ClearOperationErrors();
        session_strategy->fail_connect = false;

        auto gate = std::make_shared<Gate>();
        auto entered = gate->entered.get_future();
        Tests::ObservableFixture queued(std::make_unique<FileProfileRepository>(root / "profiles"),
                          importer, std::make_unique<Partout::Tunnel>(std::make_unique<BlockingTunnel>(gate)));
        Wait(queued);
        queued.tunnel.Connect(Example(p.id));
        assert(entered.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
        assert(queued.tunnel.Snapshot().busy);
        assert(!queued.profiles.Snapshot().busy);
        queued.tunnel.Disconnect(p.id);
        assert(queued.executor.CurrentActivity().busy);
        gate->release.set_value();
        Wait(queued);
        assert(!queued.tunnel.Snapshot().busy && !queued.profiles.Snapshot().busy);
        assert(!queued.profiles.Snapshot().failure.has_value());
        assert(queued.tunnel.Snapshot().tunnels.at(0).status.value == Status::disconnected);

        auto delayed = std::make_unique<ControlledTunnel>();
        delayed->fake.Save(p);
        delayed->fake.Connect(p.id);
        delayed->delayed_disconnect = true;
        auto *delayed_strategy = delayed.get();
        Tests::ObservableFixture removal(std::make_unique<FileProfileRepository>(root / "profiles"),
            importer, std::make_unique<Partout::Tunnel>(std::move(delayed)));
        Wait(removal);
        removal.profiles.Remove({p.id});
        Wait(removal);
        assert(!removal.profiles.Snapshot().failure.has_value());
        assert(removal.tunnel.Snapshot().available);
        assert(!removal.tunnel.Snapshot().errors.failure.has_value());
        assert(removal.profiles.Snapshot().profiles.empty());
        assert(reopened.Fetch().empty());
        // Keep the Windows registration until disconnect actually finishes.
        assert(delayed_strategy->fake.Fetch().size() == 1);
        delayed_strategy->fake.SetStatus(p.id, Partout::Models::TunnelStatus::inactive);
        removal.tunnel.Refresh();
        Wait(removal);
        assert(removal.tunnel.Snapshot().available);
        assert(removal.tunnel.Snapshot().tunnels.empty());
        assert(!removal.tunnel.Snapshot().errors.failure.has_value());
    } catch (...) {
        std::filesystem::remove_all(root);
        try {
            throw;
        } catch (const std::exception &error) {
            std::cerr << "Application test failed: " << error.what() << std::endl;
        } catch (...) {
            std::cerr << "Application test failed with an unknown exception." << std::endl;
        }
        return 1;
    }
    std::filesystem::remove_all(root);
    std::cout << "Persistence, import, reconciliation and failure-state checks passed.\n";
}
