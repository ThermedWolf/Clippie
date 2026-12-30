import QtQuick

// The small version of a copied image. The card around it says what it is.
Image {
    visible: source.toString() !== ""
    fillMode: Image.PreserveAspectFit
    horizontalAlignment: Image.AlignLeft
    // Nothing of a copy stays in memory once its card is gone.
    cache: false
    mipmap: true
    Accessible.ignored: true
}
