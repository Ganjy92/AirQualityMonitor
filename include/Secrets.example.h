#pragma once

// Secrets.example.h
//
// Copy this file to Secrets.h (same folder) to change these values.
// AppConfig.h automatically uses Secrets.h when it exists, otherwise these
// defaults.
//
// The Wi-Fi credentials, device name, hostname and remote API key are NOT
// set here any more: on first boot the device starts the access point
// "airmonitor-setup" with the setup page http://airmonitor.local/login
// (see README, "First setup").
//
// Secrets.h is excluded from version control (see .gitignore).
// Do NOT commit Secrets.h. Commit Secrets.example.h only.

namespace airmonitor {
namespace secrets {

// Password of the "<hostname>-setup" access point (min. 8 characters,
// otherwise the access point is open). Change it before deploying.
constexpr const char* kApPassword = "airmonitor";
constexpr const char* kNtpServer = "pool.ntp.org";

} // namespace secrets
} // namespace airmonitor
