#include "LicenseManager.h"
#include "HomeDistoPublicKey.h"

namespace
{
    juce::String sanitizeLicensee(juce::String text)
    {
        text = text.trim().replaceCharacter('|', ' ');

        while (text.contains("  "))
            text = text.replace("  ", " ");

        return text.substring(0, 96).trim();
    }
}


//==============================================================================
LicenseManager::LicenseManager()
{
    loadStoredLicense();
}


//==============================================================================
juce::File LicenseManager::getLicenseFile() const
{
    auto dir =
        juce::File::getSpecialLocation(
            juce::File::userApplicationDataDirectory)
            .getChildFile("Dubtach")
            .getChildFile("Home-Disto");

    dir.createDirectory();

    return dir.getChildFile("license.dat");
}


//==============================================================================
bool LicenseManager::verifyCode(
    const juce::String& code,
    juce::String& licenseeOut,
    dubtach::LicenseStatus* statusOut) const
{
    // All the cryptography lives in DubtachLicenseCore.h (shared by every Dubtach plugin).
    // Accepted: a code starting HD2, signed with the website's key, whose payload says
    // HOMEDISTO | 2 | FULL | <licensee>.
    dubtach::Expected expected;
    expected.product = kProductId;
    expected.version = kLicenseVersion;
    expected.type = "FULL";
    expected.head = kCodePrefix;

    static const dubtach::PublicKey publicKey{ std::string(HomeDistoLicense::kPublicKey) };

    const auto result =
        dubtach::verifyLicense(code.trim().toStdString(), publicKey, expected);

    if (statusOut != nullptr)
        *statusOut = result.status;

    if (!result.valid())
        return false;

    auto licensee =
        sanitizeLicensee(juce::String::fromUTF8(result.info.licensee.c_str()));

    if (licensee.isEmpty())
    {
        if (statusOut != nullptr)
            *statusOut = dubtach::LicenseStatus::UnreadableContents;

        return false;
    }

    licenseeOut = licensee;

    return true;
}


//==============================================================================
bool LicenseManager::activate(
    const juce::String& activationCodeToStore)
{
    juce::String verifiedLicensee;
    auto status = dubtach::LicenseStatus::NotACode;

    if (!verifyCode(
            activationCodeToStore,
            verifiedLicensee,
            &status))
    {
        lastActivationMessage =
            juce::String(dubtach::describe(status));

        return false;
    }

    lastActivationMessage.clear();

    activationCode =
        activationCodeToStore.trim();

    licenseeName =
        verifiedLicensee;

    activated.store(
        true,
        std::memory_order_release);

    storeLicense(
        activationCode,
        licenseeName);

    return true;
}


//==============================================================================
void LicenseManager::deactivate()
{
    activated.store(
        false,
        std::memory_order_release);

    activationCode.clear();
    licenseeName.clear();

    clearStoredLicense();
}


//==============================================================================
juce::String LicenseManager::getLicenseeName() const
{
    return licenseeName;
}


//==============================================================================
juce::String LicenseManager::getStoredActivationCode() const
{
    return activationCode;
}


//==============================================================================
void LicenseManager::loadStoredLicense()
{
    auto file =
        getLicenseFile();

    if (!file.existsAsFile())
        return;


    auto xml =
        juce::parseXML(file);

    if (xml == nullptr)
        return;


    auto storedCode =
        xml->getStringAttribute("code").trim();

    if (storedCode.isEmpty())
        return;


    juce::String verifiedLicensee;

    if (verifyCode(
            storedCode,
            verifiedLicensee))
    {
        activationCode =
            storedCode;

        licenseeName =
            verifiedLicensee;

        activated.store(
            true,
            std::memory_order_release);
    }
    else
    {
        clearStoredLicense();
    }
}


//==============================================================================
void LicenseManager::storeLicense(
    const juce::String& code,
    const juce::String& licensee)
{
    auto xml =
        std::make_unique<juce::XmlElement>(
            "HomeDistoLicense");

    xml->setAttribute(
        "code",
        code);

    xml->setAttribute(
        "licensee",
        licensee);

    getLicenseFile()
        .replaceWithText(
            xml->toString());
}


//==============================================================================
void LicenseManager::clearStoredLicense()
{
    getLicenseFile().deleteFile();
}