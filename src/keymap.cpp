#include "keymap.h"
#include "keysink.h"

#include <iterator>
#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

namespace
{
std::shared_ptr<xkb_context> newContext()
{
    return {xkb_context_new(XKB_CONTEXT_NO_FLAGS), xkb_context_unref};
}
}

std::shared_ptr<Keymap> Keymap::fromText(const QByteArray &text)
{
    const auto context = newContext();
    xkb_keymap *keymap = xkb_keymap_new_from_string(context.get(), text.constData(), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    return std::shared_ptr<Keymap>(keymap ? new Keymap(keymap) : nullptr);
}

std::shared_ptr<Keymap> Keymap::fromNames(const char *layouts, const char *variants)
{
    const auto context = newContext();
    const xkb_rule_names names{"evdev", "pc105", layouts, variants, ""};
    xkb_keymap *keymap = xkb_keymap_new_from_names(context.get(), &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    return std::shared_ptr<Keymap>(keymap ? new Keymap(keymap) : nullptr);
}

Keymap::Keymap(xkb_keymap *keymap)
    : m_keymap(keymap, xkb_keymap_unref)
{
    setGroup(0);
}

void Keymap::setGroup(int group)
{
    m_strokes.clear();
    xkb_keymap *keymap = m_keymap.get();
    m_name = QString::fromUtf8(xkb_keymap_layout_get_name(keymap, xkb_layout_index_t(group)));
    const auto maskOf = [keymap](const char *name) -> xkb_mod_mask_t {
        const xkb_mod_index_t index = xkb_keymap_mod_get_index(keymap, name);
        return index == XKB_MOD_INVALID ? 0 : 1u << index;
    };
    const xkb_mod_mask_t shift = maskOf(XKB_MOD_NAME_SHIFT);
    const xkb_mod_mask_t altGr = maskOf("Mod5");

    for (int code = 1; code <= MaxKeyCode; ++code) {
        const auto key = xkb_keycode_t(code + 8);
        const xkb_layout_index_t groups = xkb_keymap_num_layouts_for_key(keymap, key);
        if (groups == 0)
            continue;
        const xkb_layout_index_t keyGroup = xkb_layout_index_t(group) < groups ? xkb_layout_index_t(group) : 0;
        const xkb_level_index_t levels = xkb_keymap_num_levels_for_key(keymap, key, keyGroup);
        for (xkb_level_index_t level = 0; level < levels; ++level) {
            const xkb_keysym_t *symbols = nullptr;
            if (xkb_keymap_key_get_syms_by_level(keymap, key, keyGroup, level, &symbols) != 1)
                continue;
            // Not the numeric keypad: what it types depends on Num Lock.
            if (symbols[0] >= XKB_KEY_KP_Space && symbols[0] <= XKB_KEY_KP_Equal)
                continue;
            const char32_t character = xkb_keysym_to_utf32(symbols[0]);
            if (character < 0x20 || character == 0x7f)
                continue;

            xkb_mod_mask_t masks[16];
            const size_t count = xkb_keymap_key_get_mods_for_level(keymap, key, keyGroup, level, masks, std::size(masks));
            for (size_t i = 0; i < count; ++i) {
                if (masks[i] & ~(shift | altGr))
                    continue; // needs Caps Lock, for example
                QList<int> stroke;
                if (masks[i] & shift)
                    stroke.append(KEY_LEFTSHIFT);
                if (masks[i] & altGr)
                    stroke.append(KEY_RIGHTALT);
                stroke.append(code);
                const auto known = m_strokes.constFind(character);
                if (known == m_strokes.constEnd() || stroke.size() < known->size())
                    m_strokes.insert(character, stroke);
            }
        }
    }
}

QList<QList<int>> Keymap::strokes(const QString &text, QString *missing) const
{
    QList<QList<int>> result;
    for (const char32_t character : text.toUcs4()) {
        const auto it = m_strokes.constFind(character);
        if (it == m_strokes.constEnd()) {
            *missing = QString::fromUcs4(&character, 1);
            return {};
        }
        result.append(*it);
    }
    return result;
}
