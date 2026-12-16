#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "libslic3r/MixedFilament.hpp"
#include "libslic3r/NativeGradient.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/PrintConfig.hpp"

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

TEST_CASE("Fuzzy volumes retain the object domain", "[gradient][native]")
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
    REQUIRE(volume->extruder_id() == 5);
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

TEST_CASE("Native part gradients reject parameter modifiers explicitly", "[gradient][native]")
{
    NoAutoRecipes no_auto;
    Model         model;
    auto*         object = model.add_object();
    object->config.set_key_value("extruder", new ConfigOptionInt(5));
    object->add_volume(TriangleMesh(make_cube(20., 20., 20.)));
    auto* modifier = object->add_volume(TriangleMesh(make_cube(10., 10., 10.)));
    modifier->set_type(ModelVolumeType::PARAMETER_MODIFIER);
    DynamicPrintConfig config;
    config.set_key_value("dithering_local_z_whole_objects", new ConfigOptionBool(true));
    config.set_key_value("dithering_local_z_infill", new ConfigOptionBool(true));
    config.set_key_value("filament_colour", new ConfigOptionStrings(colours));
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(row + ",rp1"));
    REQUIRE_THROWS_WITH(prepare_native_gradient_parts(model, config),
                        "Native per-part gradients with parameter modifiers are not yet supported");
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
