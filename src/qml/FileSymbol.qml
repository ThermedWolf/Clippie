import QtQuick

// Tells copied files from a text that looks like their names. The text beside it says the rest.
Symbol {
    required property Tokens tokens

    width: tokens.lockSize
    height: tokens.lockSize
    color: tokens.textMuted
    Accessible.ignored: true
    // A sheet of paper with a folded corner.
    path: "M6 2H13V9H20V20A2 2 0 0 1 18 22H6A2 2 0 0 1 4 20V4A2 2 0 0 1 6 2ZM15 2.6L19.4 7H15V2.6Z"
}
