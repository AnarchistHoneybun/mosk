// Pointer and keyboard input for a nested KWin, one command per line of input:
//   move:X,Y  rel:DX,DY  down[:right]  up[:right]  key:CODE  keydown:CODE  keyup:CODE  sleep:MS
//   done (prints "done" once everything before it has been sent)
#include "fake-input-client-protocol.h"

#include <linux/input-event-codes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static struct org_kde_kwin_fake_input *fake;

static void global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    (void)data;
    (void)version;
    if (strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0)
        fake = wl_registry_bind(registry, name, &org_kde_kwin_fake_input_interface, 4);
}

static void global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

int main(void)
{
    static const struct wl_registry_listener listener = {global, global_remove};
    struct wl_display *display = wl_display_connect(NULL);
    if (!display)
        return 1;
    wl_registry_add_listener(wl_display_get_registry(display), &listener, NULL);
    wl_display_roundtrip(display);
    if (!fake) {
        fprintf(stderr, "no fake input\n");
        return 1;
    }
    org_kde_kwin_fake_input_authenticate(fake, "mosk tests", "tests");
    // One device for the whole test, like a real mouse. The seat gains a
    // pointer when it appears, and clients need time to notice.
    org_kde_kwin_fake_input_pointer_motion(fake, 0, 0);
    wl_display_roundtrip(display);
    const char *setting = getenv("FAKEINPUT_DELAY_MS");
    const int delay = setting ? atoi(setting) : 30;
    char command[64];
    while (scanf("%63s", command) == 1) {
        double x, y;
        int n;
        const int button = strstr(command, ":right") ? BTN_RIGHT : BTN_LEFT;
        if (sscanf(command, "move:%lf,%lf", &x, &y) == 2) {
            org_kde_kwin_fake_input_pointer_motion_absolute(fake, wl_fixed_from_double(x), wl_fixed_from_double(y));
        } else if (sscanf(command, "rel:%lf,%lf", &x, &y) == 2) {
            org_kde_kwin_fake_input_pointer_motion(fake, wl_fixed_from_double(x), wl_fixed_from_double(y));
        } else if (strncmp(command, "down", 4) == 0) {
            org_kde_kwin_fake_input_button(fake, button, 1);
        } else if (strncmp(command, "up", 2) == 0) {
            org_kde_kwin_fake_input_button(fake, button, 0);
        } else if (sscanf(command, "keydown:%d", &n) == 1) {
            org_kde_kwin_fake_input_keyboard_key(fake, n, 1);
        } else if (sscanf(command, "keyup:%d", &n) == 1) {
            org_kde_kwin_fake_input_keyboard_key(fake, n, 0);
        } else if (sscanf(command, "key:%d", &n) == 1) {
            org_kde_kwin_fake_input_keyboard_key(fake, n, 1);
            org_kde_kwin_fake_input_keyboard_key(fake, n, 0);
        } else if (strcmp(command, "done") == 0) {
            puts("done");
            fflush(stdout);
        } else if (sscanf(command, "sleep:%d", &n) == 1) {
            wl_display_roundtrip(display);
            usleep(n * 1000);
        } else {
            fprintf(stderr, "bad command: %s\n", command);
            return 1;
        }
        wl_display_roundtrip(display);
        usleep(delay * 1000);
    }
    return 0;
}
