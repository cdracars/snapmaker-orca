#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "libslic3r/MixedFilament.hpp"
#include "libslic3r/NativeGradient.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/Format/bbs_3mf.hpp"
#include "libslic3r/PresetBundle.hpp"
#include <boost/filesystem.hpp>
#include <cstdlib>
#include "libslic3r/Utils.hpp"

using namespace Slic3r;
using Catch::Matchers::WithinAbs;

namespace {
struct NoAutoRecipes
{
    const bool previous = MixedFilamentManager::auto_generate_enabled();
    NoAutoRecipes() { MixedFilamentManager::set_auto_generate_enabled(false); }
    ~NoAutoRecipes() { MixedFilamentManager::set_auto_generate_enabled(previous); }
};
const std::vector<std::string> colours{"#00FFFF", "#FF00FF", "#FFFF00", "#FFFFFF"};
const std::string              row = "1,2,1,1,50,0,g,w,m0,z2,xa0,xb0,d0,o0,u1,cm3,r1/0.8/0.2";

DynamicPrintConfig part_config()
{
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    return config;
}
} // namespace

TEST_CASE("Native gradient recipes roundtrip curves and part domains", "[gradient][native]")
{
    NoAutoRecipes        no_auto;
    MixedFilamentManager manager;
    manager.load_custom_entries(row + ",rc0:0.8:0:0|0.4:0.35:0:0|1:0.2:0:0,rp1", colours);
    REQUIRE(manager.enabled_count() == 1);
    const auto& first = manager.mixed_filaments().front();
    REQUIRE(first.gradient_enabled);
    REQUIRE(first.gradient_per_part);
    REQUIRE_THAT(sample_gradient_curve(first.gradient_curve, 0.2), WithinAbs(0.575, 1e-12));
    MixedFilamentManager restored;
    restored.load_custom_entries(manager.serialize_custom_entries(), colours);
    REQUIRE(restored.mixed_filaments() == manager.mixed_filaments());
    REQUIRE_THROWS(manager.load_custom_entries(row + ",rc0:0.8|0:0.2", colours));
    REQUIRE_THROWS(manager.load_custom_entries(row + ",rc0:0.8|1:0.2,rp2", colours));
    REQUIRE_THROWS(manager.load_custom_entries(row + ",g123,rc0:0.8|1:0.2", colours));
    REQUIRE_THROWS(manager.load_custom_entries(row + ",12,rc0:0.8|1:0.2", colours));
}

TEST_CASE("Native part domains compile on a model copy without moving geometry", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         source;
    auto*         object = source.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    for (int i = 0; i < 3; ++i)
        object->add_volume(TriangleMesh(make_cube(20., 20., 10. + i * 10.)));
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    Model compiled;
    compiled.assign_copy(source);
    REQUIRE(prepare_native_gradient_parts(compiled, config));
    REQUIRE_FALSE(prepare_native_gradient_parts(compiled, config));
    for (size_t i = 0; i < 3; ++i) {
        REQUIRE(source.objects[0]->volumes[i]->extruder_id() == 5);
        REQUIRE(compiled.objects[0]->volumes[i]->extruder_id() == int(6 + i));
        REQUIRE(compiled.objects[0]->volumes[i]->id() == source.objects[0]->volumes[i]->id());
        REQUIRE(compiled.objects[0]->volumes[i]->mesh().its.vertices == source.objects[0]->volumes[i]->mesh().its.vertices);
    }
    MixedFilamentManager manager;
    manager.load_custom_entries(config.opt_string("mixed_filament_definitions"), colours);
    REQUIRE(manager.enabled_count() == 4);
    for (const auto& recipe : manager.mixed_filaments())
        REQUIRE_FALSE(recipe.gradient_per_part);
}

TEST_CASE("Fuzzy volumes retain their settings with independent part domains", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    auto* volume = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    volume->config.set_key_value("fuzzy_skin", new ConfigOptionEnum<FuzzySkinType>(FuzzySkinType::External));
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE(prepare_native_gradient_parts(model, config));
    REQUIRE(volume->extruder_id() == 6);
    REQUIRE(volume->config.get().option<ConfigOptionEnum<FuzzySkinType>>("fuzzy_skin")->value == FuzzySkinType::External);
}

TEST_CASE("Inactive part gradients do not require planner settings or duplicate parts", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    auto*              volume = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    DynamicPrintConfig config;
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",r0/0.8/0.2,rp1"));
    REQUIRE(prepare_native_gradient_parts(model, config));
    REQUIRE(volume->extruder_id() == 5);
    MixedFilamentManager manager;
    manager.load_custom_entries(config.opt_string("mixed_filament_definitions"), colours);
    REQUIRE(manager.mixed_filaments().size() == 1);
}

TEST_CASE("Native part gradients retain parameter modifier settings", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto* modifier = object->add_volume(TriangleMesh(make_cube(10., 10., 10.)));
    modifier->set_type(ModelVolumeType::PARAMETER_MODIFIER);
    modifier->config.set_key_value("sparse_infill_density", new ConfigOptionPercent(73.));
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE_NOTHROW(prepare_native_gradient_parts(model, config));
    PrintRegionConfig defaults;
    const auto        part     = region_config_from_model_volume(defaults, nullptr, *object->volumes.front(), 6);
    const auto        modified = region_config_from_model_volume(part, nullptr, *modifier, 6);
    REQUIRE(modified.wall_filament.value == 6);
    REQUIRE_THAT(modified.sparse_infill_density.value, WithinAbs(73., 1e-12));
}

TEST_CASE("Native part gradients retain height range overrides", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    auto* part  = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto& range = object->layer_config_ranges[{5., 10.}];
    range.set_key_value("wall_filament", new ConfigOptionInt(3));
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE_NOTHROW(prepare_native_gradient_parts(model, config));
    PrintRegionConfig defaults;
    const auto        modified = region_config_from_model_volume(defaults, &range.get(), *part, 6);
    REQUIRE(modified.wall_filament.value == 3);
    REQUIRE(modified.sparse_infill_filament.value == 6);
}

TEST_CASE("Native part gradients retain material override precedence on a print copy", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         source;
    auto*         material = source.add_material("gradient");
    material->config.set_key_value("extruder", new ConfigOptionInt(5));
    material->config.set_key_value("wall_filament", new ConfigOptionInt(0));
    material->config.set_key_value("wall_loops", new ConfigOptionInt(4));
    auto* object = source.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(1));
    auto* part = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    part->config.set_key_value("wall_filament", new ConfigOptionInt(3));
    part->set_material_id("gradient");
    Model compiled;
    compiled.assign_copy(source);
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE_NOTHROW(prepare_native_gradient_parts(compiled, config));
    PrintRegionConfig defaults;
    const auto        effective = region_config_from_model_volume(defaults, nullptr, *compiled.objects.front()->volumes.front(), 6);
    REQUIRE(effective.wall_filament.value == 6);
    REQUIRE(effective.wall_loops.value == 4);
    REQUIRE(part->material_id() == "gradient");
    REQUIRE(part->config.opt_int("wall_filament") == 3);
    REQUIRE(material->config.opt_int("extruder") == 5);
}

TEST_CASE("GUI object imports retain shared and unused material records", "[gradient][native][material-import]")
{
    NoAutoRecipes no_auto;
    Model         source;
    auto*         shared = source.add_material("shared");
    shared->config.set_key_value("extruder", new ConfigOptionInt(5));
    shared->attributes["name"] = "Shared & \"gradient\"";
    source.add_material("unused")->config.set_key_value("wall_loops", new ConfigOptionInt(7));
    source.add_material("shared_import_1");
    for (int i = 0; i < 2; ++i) {
        auto* part = source.add_object()->add_volume(TriangleMesh(make_cube(10., 10., 10.)));
        part->set_material_id("shared");
    }
    Model destination;
    destination.add_material("shared")->config.set_key_value("extruder", new ConfigOptionInt(2));
    const auto ids = destination.copy_materials(source);
    REQUIRE(ids.at("shared") == "shared_import_2");
    REQUIRE(destination.get_material("shared")->config.opt_int("extruder") == 2);
    REQUIRE(destination.get_material("unused")->config.opt_int("wall_loops") == 7);
    for (const auto* object : source.objects) {
        auto* imported = destination.add_object(*object);
        for (auto* volume : imported->volumes)
            volume->set_material_id(ids.at(volume->material_id()));
    }
    REQUIRE(destination.objects[0]->volumes[0]->material() == destination.objects[1]->volumes[0]->material());
    REQUIRE(destination.objects[0]->volumes[0]->material()->attributes == shared->attributes);
    REQUIRE(source.objects[0]->volumes[0]->material_id() == "shared");
    auto config = part_config();
    REQUIRE_NOTHROW(prepare_native_gradient_parts(destination, config));
    REQUIRE(source.get_material("shared")->config.opt_int("extruder") == 5);
    Model      fresh;
    const auto original_ids = fresh.copy_materials(source);
    REQUIRE(original_ids.at("shared") == "shared");
    REQUIRE(fresh.materials.size() == source.materials.size());
    REQUIRE(fresh.get_material("shared")->id() != shared->id());
    fresh.get_material("shared")->config.set_key_value("extruder", new ConfigOptionInt(1));
    REQUIRE(shared->config.opt_int("extruder") == 5);
    REQUIRE(fresh.copy_materials(fresh).at("shared") == "shared");
    REQUIRE(fresh.materials.size() == source.materials.size());
}

TEST_CASE("Native part gradients enforce the existing virtual filament limit", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    for (size_t i = 0; i < MAXIMUM_FILAMENT_NUMBER - colours.size(); ++i)
        object->add_volume(TriangleMesh(make_cube(2., 2., 2.)));
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE_THROWS_WITH(prepare_native_gradient_parts(model, config), "Native per-part gradients exceed the internal filament limit");
}

TEST_CASE("Native part domains include feature-specific recipe assignments", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(1));
    object->config.set_key_value("wall_filament", new ConfigOptionInt(5));
    object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    object->add_volume(TriangleMesh(make_cube(20., 20., 10.)));
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE(prepare_native_gradient_parts(model, config));
    for (size_t i = 0; i < 2; ++i) {
        const auto& part = object->volumes[i];
        REQUIRE(part->extruder_id() == 1);
        REQUIRE(part->config.opt_int("wall_filament") == int(6 + i));
        REQUIRE(part->config.opt_int("sparse_infill_filament") == 1);
        REQUIRE(part->config.opt_int("solid_infill_filament") == 1);
    }
}

TEST_CASE("A shared modifier introduces independent gradients on physical parts", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(3));
    object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    object->add_volume(TriangleMesh(make_cube(20., 20., 10.)));
    auto* modifier = object->add_volume(TriangleMesh(make_cube(30., 30., 30.)));
    modifier->set_type(ModelVolumeType::PARAMETER_MODIFIER);
    modifier->config.set_key_value("extruder", new ConfigOptionInt(5));
    auto* nested = object->add_volume(TriangleMesh(make_cube(10., 10., 10.)));
    nested->set_type(ModelVolumeType::PARAMETER_MODIFIER);
    nested->config.set_key_value("wall_filament", new ConfigOptionInt(5));
    nested->config.set_key_value("sparse_infill_filament", new ConfigOptionInt(2));
    auto config = part_config();
    REQUIRE(prepare_native_gradient_parts(model, config));
    PrintRegionConfig defaults;
    for (size_t i = 0; i < 2; ++i) {
        const auto* part = object->volumes[i];
        REQUIRE(part->native_gradient_filaments.at(5) == int(6 + i));
        const auto base = region_config_from_model_volume(defaults, nullptr, *part, 7);
        REQUIRE(base.wall_filament.value == 3);
        const auto modified = region_config_from_model_volume(base, nullptr, *modifier, 7, part);
        REQUIRE(modified.wall_filament.value == int(6 + i));
        const auto overlap = region_config_from_model_volume(modified, nullptr, *nested, 7, part);
        REQUIRE(overlap.wall_filament.value == int(6 + i));
        REQUIRE(overlap.sparse_infill_filament.value == 2);
    }
    REQUIRE(modifier->config.opt_int("extruder") == 5);
    Model copied;
    copied.assign_copy(model);
    REQUIRE(copied.objects.front()->volumes.front()->native_gradient_filaments == object->volumes.front()->native_gradient_filaments);
}

TEST_CASE("Height ranges can introduce a part gradient absent from its base settings", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(3));
    auto* part  = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto& range = object->layer_config_ranges[{5., 10.}];
    range.set_key_value("extruder", new ConfigOptionInt(5));
    auto config = part_config();
    REQUIRE(prepare_native_gradient_parts(model, config));
    PrintRegionConfig defaults;
    REQUIRE(region_config_from_model_volume(defaults, nullptr, *part, 6).wall_filament.value == 3);
    REQUIRE(region_config_from_model_volume(defaults, &range.get(), *part, 6).wall_filament.value == 6);
}

TEST_CASE("Invalid source filament references cannot bind newly allocated gradient aliases", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    auto* part     = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto* modifier = object->add_volume(TriangleMesh(make_cube(10., 10., 10.)));
    modifier->set_type(ModelVolumeType::PARAMETER_MODIFIER);
    modifier->config.set_key_value("extruder", new ConfigOptionInt(6));
    auto config = part_config();
    REQUIRE(prepare_native_gradient_parts(model, config));
    PrintRegionConfig defaults;
    const auto        base = region_config_from_model_volume(defaults, nullptr, *part, 6);
    REQUIRE(base.wall_filament.value == 6);
    REQUIRE(region_config_from_model_volume(base, nullptr, *modifier, 6, part).wall_filament.value == 1);
}

TEST_CASE("Cached modifier regions preserve their originating part across Print apply", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto* second = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    second->translate(Vec3d(30., 0., 0.));
    auto* modifier = object->add_volume(TriangleMesh(make_cube(60., 30., 10.)));
    modifier->set_type(ModelVolumeType::PARAMETER_MODIFIER);
    modifier->config.set_key_value("wall_filament", new ConfigOptionInt(5));
    modifier->config.set_key_value("sparse_infill_density", new ConfigOptionPercent(73.));
    object->add_instance();
    auto config = DynamicPrintConfig::full_print_config();
    config.set_num_extruders(4);
    config.set_num_filaments(4);
    config.option<ConfigOptionFloats>("filament_diameter")->values = {1.75, 1.75, 1.75, 1.75};
    config.apply(part_config());
    Print print;
    print.set_status_silent();
    const auto assignments = [&]() {
        std::set<std::pair<int, int>> result;
        for (const auto& region : print.objects().front()->shared_regions()->layer_ranges.front().volume_regions)
            if (region.model_volume->is_modifier())
                result.emplace(region.region->config().wall_filament.value, region.region->config().sparse_infill_filament.value);
        return result;
    };
    print.apply(model, config);
    REQUIRE(print.objects().size() == 1);
    const std::set<std::pair<int, int>> before{{6, 6}, {7, 7}};
    REQUIRE(assignments() == before);
    modifier->config.set_key_value("wall_filament", new ConfigOptionInt(3));
    print.apply(model, config);
    REQUIRE(print.objects().size() == 1);
    const std::set<std::pair<int, int>> after{{3, 6}, {3, 7}};
    REQUIRE(assignments() == after);
    REQUIRE(object->volumes.front()->native_gradient_filaments.empty());
}

TEST_CASE("Material overrides slice an actual multipart 3MF through the native API", "[gradient][native]")
{
    NoAutoRecipes             no_auto;
    auto                      config = DynamicPrintConfig::full_print_config();
    ConfigSubstitutionContext substitutions{ForwardCompatibilitySubstitutionRule::Enable};
    Model                     model;
    PlateDataPtrs             plates;
    std::vector<Preset*>      presets;
    bool                      is_bbl = false;
    Semver                    version;
    const std::string         path = std::string(TEST_DATA_DIR) + "/native_gradients/parts.3mf";
    const bool loaded = load_bbs_3mf(path.c_str(), &config, &substitutions, &model, &plates, &presets, &is_bbl, &version, nullptr,
                                     LoadStrategy::LoadModel | LoadStrategy::LoadConfig | LoadStrategy::AddDefaultInstances);
    release_PlateData_list(plates);
    for (Preset* preset : presets)
        delete preset;
    REQUIRE(loaded);
    REQUIRE(model.objects.size() == 1);
    REQUIRE(model.objects.front()->volumes.size() == 3);
    auto*      part     = model.objects.front()->volumes.front();
    const auto vertices = part->mesh().its.vertices;
    auto*      material = model.add_material("gradient-material");
    material->config.set_key_value("extruder", new ConfigOptionInt(5));
    material->config.set_key_value("wall_loops", new ConfigOptionInt(4));
    part->set_material_id("gradient-material");
    part->config.set_key_value("wall_filament", new ConfigOptionInt(3));
    Print print;
    print.set_status_silent();
    print.apply(model, config);
    REQUIRE(print.objects().size() == 1);
    const auto*       printed = print.objects().front()->model_object()->volumes.front();
    const auto        alias   = printed->native_gradient_filaments.at(5);
    PrintRegionConfig defaults;
    const auto        region = region_config_from_model_volume(defaults, nullptr, *printed, 8);
    REQUIRE(region.wall_filament.value == alias);
    REQUIRE(region.wall_loops.value == 4);
    REQUIRE_NOTHROW(print.get_object(size_t{0})->slice());
    REQUIRE(print.objects().front()->layer_count() > 0);
    REQUIRE(part->mesh().its.vertices == vertices);
    REQUIRE(part->material_id() == "gradient-material");
}

TEST_CASE("Paint-only gradients compile per part while physical and implicit facets survive", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         source;
    auto*         object = source.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(3));
    for (int i = 0; i < 2; ++i) {
        auto*            part = object->add_volume(TriangleMesh(make_cube(20., 20., 10. + 10. * i)));
        TriangleSelector selector(part->mesh());
        selector.set_facet(0, EnforcerBlockerType(5));
        selector.set_facet(1, EnforcerBlockerType(2));
        REQUIRE(part->mmu_segmentation_facets.set(selector));
        // One-edge split with physical 3 and virtual 5 children.
        part->mmu_segmentation_facets.set_triangle_from_string(2, "2C0C1");
        TriangleSelector fuzzy(part->mesh());
        fuzzy.set_facet(2, EnforcerBlockerType::FUZZY_SKIN);
        REQUIRE(part->fuzzy_skin_facets.set(fuzzy));
    }
    Model compiled;
    compiled.assign_copy(source);
    auto config = part_config();
    REQUIRE(prepare_native_gradient_parts(compiled, config));
    for (size_t i = 0; i < 2; ++i) {
        const auto* part = compiled.objects.front()->volumes[i];
        REQUIRE(part->native_gradient_filaments.at(5) == int(6 + i));
        REQUIRE(part->extruder_id() == 3);
        REQUIRE(part->mmu_segmentation_facets.has_facets(*part, EnforcerBlockerType(6 + i)));
        REQUIRE(part->mmu_segmentation_facets.has_facets(*part, EnforcerBlockerType(2)));
        REQUIRE(part->mmu_segmentation_facets.has_facets_including_implicit_none(*part));
        REQUIRE_FALSE(part->mmu_segmentation_facets.has_facets(*part, EnforcerBlockerType(5)));
        const auto original_paint =
            source.objects.front()->volumes[i]->mmu_segmentation_facets.get_facets_strict(*source.objects.front()->volumes[i],
                                                                                          EnforcerBlockerType(5));
        const auto compiled_paint = part->mmu_segmentation_facets.get_facets_strict(*part, EnforcerBlockerType(6 + i));
        REQUIRE(compiled_paint.vertices == original_paint.vertices);
        REQUIRE(compiled_paint.indices == original_paint.indices);
        REQUIRE(part->fuzzy_skin_facets.equals(source.objects.front()->volumes[i]->fuzzy_skin_facets));
        REQUIRE(source.objects.front()->volumes[i]->mmu_segmentation_facets.has_facets(*source.objects.front()->volumes[i],
                                                                                       EnforcerBlockerType(5)));
    }
}

TEST_CASE("Invalid paint references cannot acquire another part's internal gradient alias", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    auto* part  = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto* other = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    other->config.set_key_value("extruder", new ConfigOptionInt(3));
    TriangleSelector selector(other->mesh());
    selector.set_facet(0, EnforcerBlockerType(6));
    REQUIRE(other->mmu_segmentation_facets.set(selector));
    auto config = part_config();
    REQUIRE(prepare_native_gradient_parts(model, config));
    REQUIRE(part->native_gradient_filaments.at(5) == 6);
    REQUIRE(other->mmu_segmentation_facets.empty());
    REQUIRE(other->native_gradient_filaments.empty());
}

TEST_CASE("Compiling painted part gradients repeatedly preserves cached print state", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(3));
    auto* part = object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    object->add_instance();
    TriangleSelector selector(part->mesh());
    selector.set_facet(0, EnforcerBlockerType(5));
    REQUIRE(part->mmu_segmentation_facets.set(selector));
    auto config = DynamicPrintConfig::full_print_config();
    config.set_num_extruders(4);
    config.set_num_filaments(4);
    config.apply(part_config());
    Print print;
    print.set_status_silent();
    print.apply(model, config);
    REQUIRE(print.get_object(size_t{0})->model_object()->volumes.front()->native_gradient_filaments.at(5) == 6);
    REQUIRE(print.apply(model, config) == Print::APPLY_STATUS_UNCHANGED);
    selector.set_facet(1, EnforcerBlockerType(5));
    REQUIRE(part->mmu_segmentation_facets.set(selector));
    REQUIRE(print.apply(model, config) != Print::APPLY_STATUS_UNCHANGED);
    REQUIRE(print.get_object(size_t{0})->model_object()->volumes.front()->native_gradient_filaments.at(5) == 6);
    REQUIRE(print.apply(model, config) == Print::APPLY_STATUS_UNCHANGED);
    selector.set_facet(0, EnforcerBlockerType(2));
    selector.set_facet(1, EnforcerBlockerType(2));
    REQUIRE(part->mmu_segmentation_facets.set(selector));
    REQUIRE(print.apply(model, config) != Print::APPLY_STATUS_UNCHANGED);
    REQUIRE(print.get_object(size_t{0})->model_object()->volumes.front()->native_gradient_filaments.empty());
}

TEST_CASE("Shared material overrides survive native 3MF save reload and slicing", "[gradient][native][MaterialSerialization]")
{
    NoAutoRecipes no_auto;
    struct Temporary3mf
    {
        const std::string             previous_temporary_dir = Slic3r::temporary_dir();
        const boost::filesystem::path directory              = boost::filesystem::temp_directory_path() /
                                                  boost::filesystem::unique_path("native-material-%%%%-%%%%-%%%%");
        const boost::filesystem::path file = directory / "saved.3mf";
        Temporary3mf()
        {
            boost::filesystem::create_directory(directory);
            Slic3r::set_temporary_dir(directory.string());
        }
        ~Temporary3mf()
        {
            Slic3r::set_temporary_dir(previous_temporary_dir);
            boost::system::error_code error;
            boost::filesystem::remove_all(directory, error);
        }
    } temporary;
    auto       config = DynamicPrintConfig::full_print_config();
    const auto load   = [&](const std::string& path, Model& model) {
        ConfigSubstitutionContext substitutions{ForwardCompatibilitySubstitutionRule::Enable};
        PlateDataPtrs             plates;
        std::vector<Preset*>      presets;
        bool                      is_bbl = false;
        Semver                    version;
        const bool loaded = load_bbs_3mf(path.c_str(), &config, &substitutions, &model, &plates, &presets, &is_bbl, &version, nullptr,
                                           LoadStrategy::LoadModel | LoadStrategy::LoadConfig | LoadStrategy::AddDefaultInstances);
        release_PlateData_list(plates);
        for (Preset* preset : presets)
            delete preset;
        return loaded;
    };
    Model model;
    REQUIRE(load(std::string(TEST_DATA_DIR) + "/native_gradients/parts.3mf", model));
    config.set_num_extruders(4);
    config.set_num_filaments(4);
    const std::string shared_id     = "shared & \"gradient\"";
    auto*             shared        = model.add_material(shared_id);
    shared->attributes["name"]      = "Cyan <mix> & literal &amp;";
    shared->attributes["multiline"] = "first\nsecond\tthird\rfourth";
    shared->config.set_key_value("extruder", new ConfigOptionInt(5));
    shared->config.set_key_value("wall_filament", new ConfigOptionInt(0));
    shared->config.set_key_value("wall_loops", new ConfigOptionInt(4));
    shared->config.set_key_value("sparse_infill_density", new ConfigOptionPercent(80.));
    shared->config.set_key_value("fuzzy_skin", new ConfigOptionEnum<FuzzySkinType>(FuzzySkinType::External));
    auto* unused               = model.add_material("unused");
    unused->attributes["note"] = "unassigned material";
    auto* object               = model.objects.front();
    object->volumes[0]->set_material_id(shared_id);
    object->volumes[1]->set_material_id(shared_id);
    object->volumes[0]->config.set_key_value("wall_filament", new ConfigOptionInt(3));
    const auto        expected_config     = shared->config.get();
    const auto        expected_attributes = shared->attributes;
    const std::string path                = temporary.file.string();
    const char*       artifacts           = std::getenv("SNAPMAKER_MATERIAL_TEST_OUTPUT");
    if (artifacts != nullptr) {
        REQUIRE_FALSE(boost::filesystem::exists(artifacts));
        REQUIRE(boost::filesystem::create_directories(artifacts));
    }
    for (int round = 0; round < 2; ++round) {
        {
            INFO("save/reload round " << round);
            StoreParams params;
            params.path     = path.c_str();
            params.model    = &model;
            params.config   = &config;
            params.strategy = SaveStrategy::Zip64 | SaveStrategy::Silence | SaveStrategy::SkipStatic | SaveStrategy::SkipAuxiliary;
            REQUIRE(store_bbs_3mf(params));
            if (artifacts != nullptr)
                boost::filesystem::copy_file(temporary.file,
                                             boost::filesystem::path(artifacts) / ("round-" + std::to_string(round + 1) + ".3mf"));
            Model restored;
            REQUIRE(load(path, restored));
            REQUIRE(restored.materials.size() == 2);
            REQUIRE(restored.materials.count(shared_id) == 1);
            REQUIRE(restored.materials.at(shared_id)->attributes == expected_attributes);
            REQUIRE(restored.materials.at(shared_id)->config.get() == expected_config);
            REQUIRE(restored.materials.at("unused")->attributes.at("note") == "unassigned material");
            REQUIRE(restored.objects.size() == 1);
            REQUIRE(restored.objects.front()->volumes.size() == 3);
            REQUIRE(restored.objects.front()->volumes[0]->material_id() == shared_id);
            REQUIRE(restored.objects.front()->volumes[1]->material_id() == shared_id);
            REQUIRE(restored.objects.front()->volumes[2]->material_id().empty());
            REQUIRE(restored.objects.front()->volumes[0]->config.opt_int("wall_filament") == 3);
            Print print;
            print.set_status_silent();
            print.apply(restored, config);
            const auto*       compiled = print.get_object(size_t{0})->model_object()->volumes.front();
            PrintRegionConfig defaults;
            const auto        effective = region_config_from_model_volume(defaults, nullptr, *compiled, 8);
            REQUIRE(effective.wall_filament.value == compiled->native_gradient_filaments.at(5));
            REQUIRE(effective.wall_loops.value == 4);
            REQUIRE_THAT(effective.sparse_infill_density.value, WithinAbs(80., 1e-12));
            REQUIRE_NOTHROW(print.get_object(size_t{0})->slice());
            REQUIRE(restored.objects.front()->volumes[0]->material_id() == shared_id);
            model.assign_copy(restored);
        }
    }
}

TEST_CASE("Native material reader rejects invalid records and preserves occupied identities", "[gradient][native][MaterialSerialization]")
{
    for (const std::string name :
         {"valid", "undefined", "version", "duplicate", "unknown-option", "invalid-value", "invalid-enum", "duplicate-key"}) {
        INFO("material fixture " << name);
        Model model;
        auto* existing               = model.add_material("shared");
        existing->attributes["name"] = "Existing";
        existing->config.set_key_value("extruder", new ConfigOptionInt(3));
        auto                      config = DynamicPrintConfig::full_print_config();
        ConfigSubstitutionContext substitutions{ForwardCompatibilitySubstitutionRule::Enable};
        PlateDataPtrs             plates;
        std::vector<Preset*>      presets;
        bool                      is_bbl = false;
        Semver                    version;
        const auto                path = std::string(TEST_DATA_DIR) + "/native_gradients/materials/" + name + ".3mf";
        const bool loaded = load_bbs_3mf(path.c_str(), &config, &substitutions, &model, &plates, &presets, &is_bbl, &version, nullptr,
                                         LoadStrategy::LoadModel | LoadStrategy::LoadConfig | LoadStrategy::AddDefaultInstances);
        release_PlateData_list(plates);
        for (auto* preset : presets)
            delete preset;
        REQUIRE(loaded == (name == "valid"));
        REQUIRE(model.materials.at("shared")->attributes.at("name") == "Existing");
        REQUIRE(model.materials.at("shared")->config.opt_int("extruder") == 3);
        if (loaded) {
            REQUIRE(model.materials.size() == 3);
            REQUIRE(model.materials.at("shared_import_1")->config.opt_int("extruder") == 5);
            for (const auto* volume : model.objects.front()->volumes)
                REQUIRE(volume->material_id() == "shared_import_1");
        }
    }
}
