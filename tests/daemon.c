#include "sinty_scheduler.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define BYTES(s) (const uint8_t *) (s), strlen(s)

static void state_tests(void)
{
    uint8_t buffer[32];
    size_t size = sinty_scheduler_serialize_enabled(true, buffer, sizeof(buffer));
    assert(sinty_scheduler_parse_enabled(buffer, size));
    assert(!sinty_scheduler_parse_enabled(BYTES("")));
    assert(sinty_scheduler_lists_module(BYTES("extra/sinty_scheduler.ko:\n")));
    assert(!sinty_scheduler_lists_module(BYTES("kernel/block/kyber-iosched.ko:\n")));
    assert(sinty_scheduler_eligible_disk(BYTES("nvme0n1")));
    assert(sinty_scheduler_eligible_disk(BYTES("sda")));
    assert(!sinty_scheduler_eligible_disk(BYTES("loop3")));
    assert(!sinty_scheduler_eligible_disk(BYTES("dm-0")));
    assert(!sinty_scheduler_eligible_disk(BYTES("zram0")));

    sinty_scheduler_SchedulerSpan active;
    const char *line = "[none] sinty kyber\n";
    assert(sinty_scheduler_active(BYTES(line), &active));
    assert(active.Length == 4 && memcmp(line + active.Start, "none", 4) == 0);
    line = "none [sinty]\n";
    assert(sinty_scheduler_active(BYTES(line), &active));
    assert(active.Length == 5 && memcmp(line + active.Start, "sinty", 5) == 0);
    assert(!sinty_scheduler_active(BYTES("none\n"), &active));

    assert(sinty_scheduler_path_allowed(1001, BYTES("/user.slice/user-1001.slice/app-x.scope")));
    assert(!sinty_scheduler_path_allowed(1001, BYTES("/user.slice/user-1002.slice/app-x.scope")));
    assert(!sinty_scheduler_path_allowed(1001, BYTES("/user.slice/user-1001.slice/")));
    assert(!sinty_scheduler_path_allowed(1001,
        BYTES("/user.slice/user-1001.slice/../../system.slice")));
    assert(!sinty_scheduler_path_allowed(1001, BYTES("/user.slice/user-1001.slice/a b")));
    assert(!sinty_scheduler_path_allowed(1001, BYTES("/system.slice/x")));

    const char *list = "# browsers\nfirefox\n  org.chromium.Chromium.desktop \ncom discord\n";
    assert(sinty_scheduler_fsync_heavy(BYTES(list),
        BYTES("/user.slice/user-1001.slice/app-firefox.scope")));
    assert(sinty_scheduler_fsync_heavy(BYTES(list),
        BYTES("/user.slice/user-1001.slice/app-org.chromium.Chromium.scope")));
    assert(sinty_scheduler_fsync_heavy(BYTES(list),
        BYTES("/user.slice/user-1001.slice/app-com_discord.scope")));
    assert(!sinty_scheduler_fsync_heavy(BYTES(list),
        BYTES("/user.slice/user-1001.slice/app-firefox-esr.scope")));
    assert(!sinty_scheduler_fsync_heavy(BYTES(list),
        BYTES("/user.slice/user-1001.slice/firefox.scope")));
    assert(!sinty_scheduler_fsync_heavy(BYTES(list),
        BYTES("/user.slice/user-1001.slice/app-.scope")));
    assert(!sinty_scheduler_fsync_heavy(BYTES("#firefox\n"),
        BYTES("/user.slice/user-1001.slice/app-firefox.scope")));
}

static void nvme_tests(void)
{
    assert(sinty_scheduler_nvme_controller(BYTES("nvme0n1p2")) == 5);
    assert(sinty_scheduler_nvme_controller(BYTES("nvme12n1")) == 6);
    assert(sinty_scheduler_nvme_controller(BYTES("sda1")) == 0);
    assert(sinty_scheduler_nvme_controller(BYTES("nvme")) == 0);
    uint8_t identify[4096] = {
        [77] = 5, [273] = 0x40, [263] = 4, [265] = 1, [266] = 0x62, [267] = 1,
        [520] = 0x5f, [525] = 1,
    };
    uint8_t health[512] = { [216] = 7 };
    uint8_t report[512];
    const size_t count = sinty_scheduler_nvme_report(report, sizeof(report), identify, health);
    assert(count > 0 && count < sizeof(report));
    report[count] = 0;
    const char *text = (const char *) report;
    assert(strstr(text, "max_transfer_kib=128\n"));
    assert(strstr(text, "hmb_preferred_kib=65536\n"));
    assert(strstr(text, "power_states=5\n"));
    assert(strstr(text, "warning_kelvin=354\n"));
    assert(strstr(text, "optional_commands=0x5f\n"));
    assert(strstr(text, "throttle_light_count=7\n"));
}

static void care_tests(void)
{
    const char *mounts = "/dev/root / erofs ro 0 0\n"
        "tmpfs /run tmpfs rw 0 0\n"
        "/dev/nvme0n1p2 /var f2fs rw,discard 0 0\n"
        "/dev/nvme0n1p2 /home f2fs rw,discard 0 0";
    sinty_scheduler_CareMount mount;
    assert(sinty_scheduler_f2fs_mount(BYTES(mounts), &mount));
    assert(mount.DeviceLength == 9 && memcmp(mounts + mount.DeviceStart, "nvme0n1p2", 9) == 0);
    assert(mount.DirLength == 4 && memcmp(mounts + mount.DirStart, "/var", 4) == 0);
    assert(!sinty_scheduler_f2fs_mount(BYTES("/dev/sda1 / ext4 rw 0 0\n"), &mount));

    sinty_scheduler_CareBand band;
    sinty_scheduler_band(243464, 100000, &band);
    assert(band.Low == 24346 && band.High == 36519);
    assert(sinty_scheduler_collect(false, 1000, band.Low, band.High));
    assert(sinty_scheduler_collect(true, 30000, band.Low, band.High));
    assert(!sinty_scheduler_collect(false, 30000, band.Low, band.High));
    assert(!sinty_scheduler_collect(true, 36519, band.Low, band.High));
    sinty_scheduler_band(243464, 1000, &band);
    assert(band.Low == 400 && band.High == 600);
    const char *psi = "some avg10=47.59 avg60=62.49 avg300=34.00 total=1\n"
        "full avg10=37.56 avg60=51.31 avg300=27.90 total=1\n";
    assert(sinty_scheduler_full_pressure(BYTES(psi)) == 37.56);
    assert(sinty_scheduler_full_pressure(BYTES("garbage")) == 0);
    assert(!sinty_scheduler_tidy(false, 100, 400, 1000));
    assert(sinty_scheduler_tidy(false, 200, 290, 1000));
    assert(sinty_scheduler_tidy(true, 250, 290, 1000));
    assert(!sinty_scheduler_tidy(false, 250, 290, 1000));
    assert(!sinty_scheduler_tidy(true, 262, 290, 1000));
    assert(!sinty_scheduler_tidy(true, 10, 0, 0));
    assert(!sinty_scheduler_collect_on_battery(false, 300, band.Low));
    assert(sinty_scheduler_collect_on_battery(false, 90, band.Low));
    assert(sinty_scheduler_collect_on_battery(true, 300, band.Low));
    assert(!sinty_scheduler_collect_on_battery(true, 400, band.Low));

    const int32_t mains_on = sinty_scheduler_mains_entry(0, BYTES("Mains 1"));
    const int32_t mains_off = sinty_scheduler_mains_entry(0, BYTES("Mains 0"));
    assert(mains_on > 0 && mains_off == 0);
    assert(sinty_scheduler_mains_entry(mains_on, BYTES("Battery 1")) > 0);
    assert(sinty_scheduler_mains_entry(mains_off, BYTES("Battery 1")) < 0);
    assert(sinty_scheduler_mains_entry(0, BYTES("Battery 1")) < 0);
}

int main(void)
{
    state_tests();
    nvme_tests();
    care_tests();
    puts("scheduler tests passed");
}
