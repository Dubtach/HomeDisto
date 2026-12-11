#pragma once
#include <JuceHeader.h>
#include <atomic>
#include "DubtachLicenseCore.h"

// Offline product licensing for Home-Disto.
// A code is HD2|<payload>|<signature>, where the payload is HOMEDISTO|2|FULL|<licensee> and the signature is a
// standard RSA PKCS#1 v1.5 signature over SHA-256. All the checking is done by DubtachLicenseCore.h, which every
// Dubtach plugin shares. The plugin contains only the public key; the matching private key lives on the website.
class LicenseManager
{
public:
    LicenseManager();

    bool isActivated() const noexcept { return activated.load(std::memory_order_acquire); }
    bool activate(const juce::String& activationCode);
    void deactivate();

    juce::String getLicenseeName() const;
    juce::String getStoredActivationCode() const;

    // Why the last activate() call was refused, in plain words (empty after a success). Message thread only.
    juce::String getLastActivationMessage() const { return lastActivationMessage; }

private:
    static constexpr const char* kProductId = "HOMEDISTO";
    static constexpr const char* kCodePrefix = "HD2";
    static constexpr int kLicenseVersion = 2;

    bool verifyCode(const juce::String& code, juce::String& licenseeOut,
                    dubtach::LicenseStatus* statusOut = nullptr) const;
    void loadStoredLicense();
    void storeLicense(const juce::String& code, const juce::String& licensee);
    void clearStoredLicense();

    juce::File getLicenseFile() const;

    std::atomic<bool> activated { false };
    juce::String licenseeName;
    juce::String activationCode;
    juce::String lastActivationMessage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LicenseManager)
};