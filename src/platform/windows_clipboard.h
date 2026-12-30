#pragma once

// What Qt does not tell about the clipboard of Windows.
namespace WindowsClipboard {

// Whether the image there is small enough, before Qt makes a copy of it.
bool imageFits();

} // namespace WindowsClipboard
