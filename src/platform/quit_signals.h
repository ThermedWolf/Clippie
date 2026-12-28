#pragma once

class QCoreApplication;

// Lets logging out, a service manager or Ctrl+C in a terminal end the app the
// normal way, so it still removes its shortcuts. Does nothing on Windows.
void quitOnTerminationSignals(QCoreApplication &app);
