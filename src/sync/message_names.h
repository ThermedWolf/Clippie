#pragma once

#include <QCborMap>
#include <QLatin1StringView>

// Field names and message types on the network. A Clippie ignores the types it does not know.
namespace MessageNames {

constexpr QLatin1StringView Type("type"), Hello("hello"), Commit("commit"), Number("number"), Reveal("reveal"),
    Accept("accept"), Decline("decline"), Remove("remove"), Sync("sync"), Bar("bar"), Color("color"), Copy("copy"),
    PrivateCopy("private"), Offer("offer"), Want("want"), Confirm("confirm"), Value("value"), Name("name"), Kind("kind"),
    Version("version"), Known("known"), Late("late"), Sequence("sequence");

// Asks for a friend's device, in place of `commit`: a Clippie that does not know those
// would make it one of the user's own, and then send it everything. `friends` in `hello`
// tells that it does.
constexpr QLatin1StringView Befriend("befriend"), Friends("friends");

// Images and files. A device tells which of the two it takes; an older one says nothing.
constexpr QLatin1StringView Takes("takes"), Image("image"), Files("files");
// The sender announces one, and the other device asks for each part of it, or refuses.
constexpr QLatin1StringView Large("large"), Next("next"), Part("part"), Refuse("refuse"), Stop("stop"), Size("size");

inline QCborMap messageOf(QLatin1StringView type, const QCborValue &value = {}) {
    QCborMap message{{Type, type}};
    if (!value.isUndefined())
        message.insert(Value, value);
    return message;
}

} // namespace MessageNames
