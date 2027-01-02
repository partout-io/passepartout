// SPDX-FileCopyrightText: 2026 Davide De Rosa
//
// SPDX-License-Identifier: GPL-3.0

#pragma once
#include <partout/frontend/BaseTunnel.h>
#include <partout/winrt/PersistentStore.h>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace Passepartout::Agent {
class VpnProfiles;
}

namespace Passepartout::Windows {

// Native connection waits release the mutex so polling and disconnection can proceed.
class Tunnel final : public Partout::BaseTunnel {
public:
    Tunnel(
        std::optional<std::wstring> package_family, std::string profile_name,
        std::string server_uri, std::string environment_prefix, bool visible = false
    );

    ~Tunnel() override;
    void Subscribe(Handler handler) override;
    void Unsubscribe() override;

    void Validate(
        const Partout::Models::TaggedProfile &candidate, const std::vector<Partout::Models::TaggedProfile> &profiles
    ) const override;
    void Prepare(const std::vector<Partout::Models::TaggedProfile> &profiles) override;
    void Save(const Partout::Models::TaggedProfile &profile) override;
    void Connect(
        const Partout::Models::TaggedProfile &profile, std::optional<Partout::TunnelCredentials> credentials = {}
    ) override;
    void Disconnect(const std::string &id) override;
    void Remove(const std::string &id) override;

    std::optional<Partout::TunnelEnvironment> Environment(const std::string &id) const override;
    std::map<std::string, Partout::TunnelEnvironment> AllEnvironments() const override;

private:
    using Deadline = std::chrono::steady_clock::time_point;
    void RequireIdle() const;
    std::optional<std::string> SelectedProfileId(const Agent::VpnProfiles &native) const;
    void SelectProfile(Agent::VpnProfiles &native, const Partout::Models::TaggedProfile &profile) const;
    void DisconnectBeforeConnect(std::unique_lock<std::mutex> &lock, Agent::VpnProfiles &native,
                                 const std::string &target);
    void Publish(Deadline deadline, bool initial = false);
    void Publish(const Agent::VpnProfiles &profiles, bool initial = false);
    void PublishTransition(const std::string &id, Partout::Models::TunnelStatus::eTunnelStatus status);
    void Deliver(std::optional<Observation> update);
    std::optional<Observation> Read(const Agent::VpnProfiles &profiles, bool initial);

    const std::wstring package_family_;
    const std::string profile_name_;
    const std::string server_uri_;
    const Partout::WinRT::PersistentStore store_;
    const bool visible_;
    struct Notifications;
    const std::unique_ptr<Notifications> notifications_;
    Handler handler_;
    std::optional<std::pair<std::string, int>> last_logged_status_;
    std::thread poller_;
};
}
