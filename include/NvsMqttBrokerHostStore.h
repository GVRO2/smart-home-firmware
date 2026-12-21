#pragma once

#include <string>

#include "MqttBrokerDiscovery.h"

class NvsMqttBrokerHostStore final : public IMqttBrokerHostStore {
public:
    std::string loadLastBrokerHost() override;
    void saveLastBrokerHost(const std::string& host) override;
};
