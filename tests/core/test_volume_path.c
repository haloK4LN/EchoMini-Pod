#include <string.h>

#include "check.h"
#include "core/volume_path.h"

static void the_internal_root_maps_to_the_volume_root(void)
{
    CHECK(strcmp(volume_internal_path("/:internal"), "/") == 0);
    CHECK(strcmp(volume_internal_path("/:internal/"), "/") == 0);
}

static void a_path_inside_keeps_its_rest(void)
{
    CHECK(strcmp(volume_internal_path("/:internal/Artist/01 Song.flac"), "/Artist/01 Song.flac") ==
          0);
}

static void card_paths_stay_on_the_card(void)
{
    CHECK(volume_internal_path("/") == NULL);
    CHECK(volume_internal_path("/Artist/01.flac") == NULL);
    CHECK(volume_internal_path("/:internals/x.flac") == NULL);
    CHECK(volume_internal_path("/:intern") == NULL);
    CHECK(volume_internal_path(":internal/x.flac") == NULL);
    CHECK(volume_internal_path("/.echo/library.db") == NULL);
}

static void the_card_root_maps_to_the_volume_root(void)
{
    CHECK(strcmp(volume_card_path("/:tf"), "/") == 0);
    CHECK(strcmp(volume_card_path("/:tf/Artist/01 Song.flac"), "/Artist/01 Song.flac") == 0);
    CHECK(volume_card_path("/") == NULL);
    CHECK(volume_card_path("/Artist/01.flac") == NULL);
    CHECK(volume_card_path("/:tfx/x.flac") == NULL);
    CHECK(volume_card_path(":tf/x.flac") == NULL);
    CHECK(volume_internal_path("/:tf/x.flac") == NULL);
    CHECK(volume_card_path("/:internal/x.flac") == NULL);
}

static void only_the_exact_name_is_the_internal_folder(void)
{
    CHECK(volume_is_internal_name(":internal", 9));
    CHECK(volume_is_internal_name(":internal/x", 9));
    CHECK(!volume_is_internal_name(":internal", 8));
    CHECK(!volume_is_internal_name("internal", 8));
    CHECK(!volume_is_internal_name(":Internal", 9));
}

static void only_the_exact_name_is_the_card_folder(void)
{
    CHECK(volume_is_card_name(":tf", 3));
    CHECK(!volume_is_card_name(":tf", 2));
    CHECK(!volume_is_card_name(":tfx", 4));
    CHECK(!volume_is_card_name(":TF", 3));
    CHECK(!volume_is_card_name(":internal", 9));
}

static void stripping_takes_the_volume_prefix_off(void)
{
    CHECK(strcmp(volume_strip_path("/:tf/Artist/01.flac"), "Artist/01.flac") == 0);
    CHECK(strcmp(volume_strip_path(":tf/Artist/01.flac"), "Artist/01.flac") == 0);
    CHECK(strcmp(volume_strip_path("/:internal/Artist/01.flac"), "Artist/01.flac") == 0);
    CHECK(strcmp(volume_strip_path(":internal/Artist/01.flac"), "Artist/01.flac") == 0);
    CHECK(strcmp(volume_strip_path("/Artist/01.flac"), "Artist/01.flac") == 0);
    CHECK(strcmp(volume_strip_path("Artist/01.flac"), "Artist/01.flac") == 0);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(the_internal_root_maps_to_the_volume_root),
        TEST_CASE(a_path_inside_keeps_its_rest),
        TEST_CASE(card_paths_stay_on_the_card),
        TEST_CASE(the_card_root_maps_to_the_volume_root),
        TEST_CASE(only_the_exact_name_is_the_internal_folder),
        TEST_CASE(only_the_exact_name_is_the_card_folder),
        TEST_CASE(stripping_takes_the_volume_prefix_off),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
