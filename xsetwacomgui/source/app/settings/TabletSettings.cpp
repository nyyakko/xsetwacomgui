#include "app/settings/TabletSettings.hpp"

#include "platform/hid/X11/Device.hpp"

#include <fmt/format.h>
#include <liberror/Result.hpp>
#include <liberror/Try.hpp>
#include <libexec/Execute.hpp>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <range/v3/algorithm.hpp>
#include <range/v3/view.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace liberror;

Result<TabletProfile> make_tablet_profile(std::string_view name, Device const& stylus, Device const& pad, Display const& display)
{
    TabletProfile profile {};

    profile.name = name;

    profile.stylus.name = stylus.name;
    profile.stylus.handedness = Device::Handedness::RIGHT;
    profile.stylus.area = TRY(get_stylus_default_area(stylus));
    profile.stylus.pressure = { 0, 0, 1, 1 };
    profile.stylus.forceFullArea = false;
    profile.stylus.mappings = TRY(get_device_default_button_mappings(stylus));

    profile.pad.name = pad.name;
    profile.pad.mappings = TRY(get_device_default_button_mappings(pad));

    profile.display.name = display.name;
    profile.display.area = { 0, 0, display.area.width, display.area.height };
    profile.display.forceFullArea = false;

    return profile;
}

Result<void> load_tablet_profile(TabletProfile const& profile, Device const& stylus, Device const& pad, Display const& display)
{
    TRY(set_stylus_area(stylus, profile.stylus.area));
    TRY(set_stylus_handedness(stylus, profile.stylus.handedness));
    TRY(set_stylus_pressure_curve(stylus, profile.stylus.pressure));
    TRY(set_device_button_mappings(stylus, profile.stylus.mappings));
    auto displayArea = profile.display.area;
    displayArea.offsetX += display.area.offsetX;
    displayArea.offsetY += display.area.offsetY;
    TRY(set_stylus_output_from_display_area(stylus, displayArea));

    TRY(set_device_button_mappings(pad, profile.pad.mappings));

    return {};
}

Result<TabletSettings, SettingsError> load_tablet_settings()
{
    TabletSettings settings {};

    if (!std::filesystem::exists(get_tablet_settings_file()))
    {
        return make_error<SettingsError>(SettingsError::FILE_NOT_FOUND);
    }

    try
    {
        std::ifstream stream(get_tablet_settings_file());
        std::stringstream content;
        content << stream.rdbuf();

        auto json = nlohmann::json::parse(content.str());

        if (json["version"].is_null() || json["version"].get<std::string>() != TabletSettings::SCHEMA_VERSION)
        {
            return make_error<SettingsError>(SettingsError::OUTDATED_SCHEMA);
        }

        for (auto const& profileJson : json["profiles"])
        {
            TabletProfile profile {};

            profile.name = profileJson.begin().key();

            profile.display.name = profileJson.begin().value()["display"]["name"].get<std::string>();
            profile.display.forceFullArea = profileJson.begin().value()["display"]["forceFullArea"].get<bool>();
            profile.display.area.offsetX = profileJson.begin().value()["display"]["area"]["offsetX"].get<float>();
            profile.display.area.offsetY = profileJson.begin().value()["display"]["area"]["offsetY"].get<float>();
            profile.display.area.width = profileJson.begin().value()["display"]["area"]["width"].get<float>();
            profile.display.area.height = profileJson.begin().value()["display"]["area"]["height"].get<float>();
            profile.stylus.name = profileJson.begin().value()["tablet"]["stylus"]["name"].get<std::string>();

            auto const handedness = magic_enum::enum_cast<Device::Handedness>(profileJson.begin().value()["tablet"]["stylus"]["handedness"].get<std::string>());
            if (!handedness.has_value())
            {
                return make_error<SettingsError>(SettingsError::READ_FAILURE);
            }

            profile.stylus.handedness = *handedness;
            profile.stylus.forceFullArea = profileJson.begin().value()["tablet"]["stylus"]["forceFullArea"].get<bool>();
            profile.stylus.area.offsetX = profileJson.begin().value()["tablet"]["stylus"]["area"]["offsetX"].get<float>();
            profile.stylus.area.offsetY = profileJson.begin().value()["tablet"]["stylus"]["area"]["offsetY"].get<float>();
            profile.stylus.area.width = profileJson.begin().value()["tablet"]["stylus"]["area"]["width"].get<float>();
            profile.stylus.area.height = profileJson.begin().value()["tablet"]["stylus"]["area"]["height"].get<float>();
            profile.stylus.pressure.minX = profileJson.begin().value()["tablet"]["stylus"]["pressure"]["minX"].get<float>();
            profile.stylus.pressure.minY = profileJson.begin().value()["tablet"]["stylus"]["pressure"]["minY"].get<float>();
            profile.stylus.pressure.maxX = profileJson.begin().value()["tablet"]["stylus"]["pressure"]["maxX"].get<float>();
            profile.stylus.pressure.maxY = profileJson.begin().value()["tablet"]["stylus"]["pressure"]["maxY"].get<float>();

            for (auto const& entry : profileJson.begin().value()["tablet"]["stylus"]["mappings"])
            {
                auto const value = magic_enum::enum_cast<Action>(entry.items().begin().value().get<std::string>());
                if (!value.has_value())
                {
                    return make_error<SettingsError>(SettingsError::READ_FAILURE);
                }

                profile.stylus.mappings.insert({
                    std::strtol(entry.items().begin().key().data(), nullptr, 10),
                    *value
                });
            }

            profile.pad.name = profileJson.begin().value()["tablet"]["pad"]["name"].get<std::string>();

            for (auto const& entry : profileJson.begin().value()["tablet"]["pad"]["mappings"])
            {
                auto const value = magic_enum::enum_cast<Action>(entry.items().begin().value().get<std::string>());
                if (!value.has_value())
                {
                    return make_error<SettingsError>(SettingsError::READ_FAILURE);
                }

                profile.pad.mappings.insert({
                    std::strtol(entry.items().begin().key().data(), nullptr, 10),
                    *value
                });
            }

            settings.profiles().insert({ profile.name, profile });
        }

        if (!settings.profiles().contains(json["profile"].get<std::string>()))
        {
            return make_error<SettingsError>(SettingsError::READ_FAILURE);
        }

        settings.profile(ranges::find_if(settings.profiles(), [&] (auto const& entry) {
            return entry.first == json["profile"].get<std::string>();
        }));
    }
    catch (std::exception const& error)
    {
        return make_error<SettingsError>(SettingsError::READ_FAILURE);
    }

    return settings;
}

Result<void, SettingsError> save_tablet_settings(TabletSettings const& settings)
{
    nlohmann::ordered_json json {
        { "version", TabletSettings::SCHEMA_VERSION },
        { "profile", settings.profile()->second.name },
        { "profiles", nlohmann::json::array() }
    };

    for (auto const& [name, profile] : settings.profiles() | ranges::views::filter([] (auto const& profile) { return profile.first != "INVALID"; }))
    {
        nlohmann::ordered_json profileJson {};

        profileJson[name] = {
            {
                "tablet", {
                    {
                        "stylus", {
                            { "name", profile.stylus.name },
                            { "handedness", magic_enum::enum_name<Device::Handedness>(profile.stylus.handedness) },
                            {
                                "area", {
                                    { "offsetX", profile.stylus.area.offsetX },
                                    { "offsetY", profile.stylus.area.offsetY },
                                    { "width", profile.stylus.area.width },
                                    { "height", profile.stylus.area.height }
                                }
                            },
                            {
                                "pressure", {
                                    { "minX", profile.stylus.pressure.minX },
                                    { "minY", profile.stylus.pressure.minY },
                                    { "maxX", profile.stylus.pressure.maxX },
                                    { "maxY", profile.stylus.pressure.maxY },
                                }
                            },
                            { "forceFullArea", profile.stylus.forceFullArea },
                            { "mappings", nlohmann::json::array() }
                        }
                    },
                    {
                        "pad", {
                            { "name", profile.pad.name },
                            { "mappings", nlohmann::json::array() }
                        }
                    },
                }
            },
            {
                "display", {
                    { "name", profile.display.name },
                    {
                        "area", {
                            { "offsetX", profile.display.area.offsetX },
                            { "offsetY", profile.display.area.offsetY },
                            { "width", profile.display.area.width },
                            { "height", profile.display.area.height }
                        }
                    },
                    { "forceFullArea", profile.display.forceFullArea },
                }
            }
        };

        for (auto const& mapping : profile.stylus.mappings)
        {
            nlohmann::ordered_json mappingJson {};
            mappingJson[std::to_string(mapping.first)] = magic_enum::enum_name<Action>(mapping.second);
            profileJson[name]["tablet"]["stylus"]["mappings"].push_back(mappingJson);
        }

        for (auto const& mapping : profile.pad.mappings)
        {
            nlohmann::ordered_json mappingJson {};
            mappingJson[std::to_string(mapping.first)] = magic_enum::enum_name<Action>(mapping.second);
            profileJson[name]["tablet"]["pad"]["mappings"].push_back(mappingJson);
        }

        json["profiles"].push_back(profileJson);
    }

    try
    {
        std::ofstream stream(get_tablet_settings_file());
        stream << std::setw(4) << json;
    }
    catch (std::exception const& error)
    {
        return make_error<SettingsError>(SettingsError::WRITE_FAILURE);
    }

    return {};
}

Result<void, SettingsError> migrate_tablet_settings(TabletSettings const& settings)
{
    static auto newSettingsSchema = get_application_config_path() / "tablet_settings.json";
    static auto oldSettingsSchema = get_application_config_path() / "tablet_settings.old.json";

    std::filesystem::rename(get_tablet_settings_file(), oldSettingsSchema);

    save_tablet_settings(settings);

    auto execResult = libexec::execute("xdg-open", { get_application_config_path() }, libexec::Mode::DETACHED);
    if (!execResult.has_value() || !execResult->second.empty()) return make_error<SettingsError>(SettingsError::WRITE_FAILURE);

    execResult = libexec::execute("git", { "diff", oldSettingsSchema, newSettingsSchema });
    if (!execResult.has_value() || !execResult->second.empty()) return make_error<SettingsError>(SettingsError::WRITE_FAILURE);

    try
    {
        std::ofstream stream(get_application_config_path() / "conflict.diff");
        stream << execResult->first;
    }
    catch (std::exception const& error)
    {
        return make_error<SettingsError>(SettingsError::WRITE_FAILURE);
    }

    return {};
}
