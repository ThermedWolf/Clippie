#include "hyprland_keys.h"

#include <QGuiApplication>
#include <QHash>
#include <memory>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

namespace {

using Context = std::unique_ptr<xkb_context, decltype(&xkb_context_unref)>;
using Keymap = std::unique_ptr<xkb_keymap, decltype(&xkb_keymap_unref)>;

// Hyprland always presses keys in the first layout of the user.
constexpr xkb_layout_index_t FirstLayout = 0;
constexpr size_t MostModifierSets = 16;

// The name Hyprland uses for exactly these modifiers, or nothing for others. Caps
// Lock and Num Lock are left out, since those would have to be on.
std::optional<QByteArray> namesOf(xkb_keymap *keymap, xkb_mod_mask_t modifiers) {
    static constexpr struct {
        const char *name;
        const char *hyprlandName;
    } Known[]{{XKB_MOD_NAME_SHIFT, "SHIFT"}, {XKB_MOD_NAME_MOD3, "MOD3"}, {XKB_MOD_NAME_MOD5, "MOD5"}};
    QByteArrayList names;
    for (const auto &modifier : Known) {
        const xkb_mod_index_t index = xkb_keymap_mod_get_index(keymap, modifier.name);
        if (index == XKB_MOD_INVALID || !(modifiers & (1u << index)))
            continue;
        names << modifier.hyprlandName;
        modifiers &= ~(1u << index);
    }
    return modifiers ? std::nullopt : std::optional(names.join(' '));
}

std::optional<QByteArray> modifiersFor(xkb_keymap *keymap, xkb_keycode_t key, xkb_level_index_t level) {
    xkb_mod_mask_t sets[MostModifierSets];
    const size_t count = xkb_keymap_key_get_mods_for_level(keymap, key, FirstLayout, level, sets, MostModifierSets);
    for (size_t i = 0; i < count; ++i)
        if (const auto names = namesOf(keymap, sets[i]))
            return names;
    return std::nullopt;
}

bool isOnKeypad(xkb_keysym_t symbol) {
    return symbol >= XKB_KEY_KP_Space && symbol <= XKB_KEY_KP_Equal;
}

using StrokeOf = QHash<char32_t, HyprlandKeys::Stroke>;

// Dead keys type nothing by themselves, so they have no letter here.
void addLettersOf(xkb_keymap *keymap, xkb_keycode_t key, StrokeOf &strokes) {
    const xkb_level_index_t levels = xkb_keymap_num_levels_for_key(keymap, key, FirstLayout);
    for (xkb_level_index_t level = 0; level < levels; ++level) {
        const xkb_keysym_t *symbols = nullptr;
        if (xkb_keymap_key_get_syms_by_level(keymap, key, FirstLayout, level, &symbols) != 1 || isOnKeypad(symbols[0]))
            continue;
        const char32_t letter = xkb_keysym_to_utf32(symbols[0]);
        if (!letter || strokes.contains(letter))
            continue;
        if (const auto modifiers = modifiersFor(keymap, key, level))
            strokes.insert(letter, {int(key), *modifiers});
    }
}

void readKeymap(void *data, wl_keyboard *, uint32_t format, int32_t file, uint32_t size) {
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        void *content = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, file, 0);
        if (content != MAP_FAILED) {
            const auto *text = static_cast<const char *>(content);
            *static_cast<QByteArray *>(data) = QByteArray(text, qsizetype(qstrnlen(text, size)));
            munmap(content, size);
        }
    }
    close(file);
}

constexpr wl_keyboard_listener KeymapListener{
    .keymap = readKeymap,
    .enter = [](void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {},
    .leave = [](void *, wl_keyboard *, uint32_t, wl_surface *) {},
    .key = [](void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t) {},
    .modifiers = [](void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {},
    .repeat_info = [](void *, wl_keyboard *, int32_t, int32_t) {},
};

} // namespace

QByteArray HyprlandKeys::currentKeymap() {
    const auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    // Asking for a keyboard when there is none would end the connection.
    if (!app || !app->keyboard())
        return {};
    // A keyboard for just this question, on a queue of its own: every new one is told
    // the keymap at once, and Qt keeps the events of its own keyboard.
    wl_event_queue *queue = wl_display_create_queue(app->display());
    auto *seat = static_cast<wl_seat *>(wl_proxy_create_wrapper(app->seat()));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(seat), queue);
    wl_keyboard *keyboard = wl_seat_get_keyboard(seat);
    QByteArray keymap;
    wl_keyboard_add_listener(keyboard, &KeymapListener, &keymap);
    wl_display_roundtrip_queue(app->display(), queue);
    if (wl_keyboard_get_version(keyboard) >= WL_KEYBOARD_RELEASE_SINCE_VERSION)
        wl_keyboard_release(keyboard);
    else
        wl_keyboard_destroy(keyboard);
    wl_proxy_wrapper_destroy(seat);
    wl_event_queue_destroy(queue);
    return keymap;
}

std::optional<QList<HyprlandKeys::Stroke>> HyprlandKeys::strokesFor(const QString &text, const QByteArray &keymap) {
    const Context context(xkb_context_new(XKB_CONTEXT_NO_FLAGS), &xkb_context_unref);
    const Keymap keys(keymap.isEmpty() ? nullptr
                                       : xkb_keymap_new_from_string(context.get(), keymap.constData(), XKB_KEYMAP_FORMAT_TEXT_V1,
                                                                    XKB_KEYMAP_COMPILE_NO_FLAGS),
                      &xkb_keymap_unref);
    if (!keys)
        return std::nullopt;

    StrokeOf strokeOf;
    for (xkb_keycode_t key = xkb_keymap_min_keycode(keys.get()); key <= xkb_keymap_max_keycode(keys.get()); ++key)
        addLettersOf(keys.get(), key, strokeOf);

    QList<Stroke> strokes;
    const QList<uint> letters = text.toUcs4();
    for (const uint letter : letters) {
        const auto stroke = strokeOf.constFind(letter);
        if (stroke == strokeOf.cend())
            return std::nullopt;
        strokes << *stroke;
    }
    return strokes;
}
