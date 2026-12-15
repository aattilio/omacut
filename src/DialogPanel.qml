import QtQuick

// Every dialog's panel: dark, and the chrome the theme's shell.toml names
// for its apps (its border-width, and the corners it shares with windows,
// Hyprland's rounding when the theme names none).
Rectangle {
    color: "#1c1c1e"
    border.width: theme.appBorderWidth
    border.color: "#3a3a3e"
    radius: theme.appRadius
}
