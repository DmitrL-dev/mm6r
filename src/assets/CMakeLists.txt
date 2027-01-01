find_package(libsmacker REQUIRED CONFIG)
find_package(stb REQUIRED CONFIG)
find_package(cgltf REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED CONFIG)

mm6r_add_module(assets
    SOURCES
        actor.cpp
        actor_bat.cpp
        actor_cobra.cpp
        actor_drake.cpp
        actor_face.cpp
        actor_feral.cpp
        actor_elemental.cpp
        actor_fiend.cpp
        actor_construct.cpp
        actor_aberration.cpp
        actor_speech.cpp
        actor_figure.cpp
        actor_hydra.cpp
        actor_lod.cpp
        actor_rat.cpp
        actor_spider.cpp
        actor_undead.cpp
        art_pack.cpp
        atmosphere.cpp
        asset_catalog.cpp
        cask_volume.cpp
        cgltf.cpp
        detail_map.cpp
        font_atlas.cpp
        head_sculpt.cpp
        indoor_lighting.cpp
        indoor_mesh.cpp
        indoor_sprites.cpp
        made_images.cpp
        mesh_builder.cpp
        model.cpp
        plant_volume.cpp
        ground_cover.cpp
        sprite_volume.cpp
        surface.cpp
        bedrock.cpp
        entryway.cpp
        furnishings.cpp
        waystation.cpp
        outdoor_lighting.cpp
        outdoor_mesh.cpp
        water_sprites.cpp
        fire_light.cpp
        facade.cpp
        fire_sprites.cpp
        still_water.cpp
        trails.cpp
        smacker_video.cpp
        stb_image.cpp
        texture_flow.cpp
        texture_seams.cpp
    DEPS
        mm6r::core
        mm6r::data
)

# libsmacker stays an implementation detail of the video decoder.
target_link_libraries(mm6r_assets PRIVATE libsmacker::libsmacker)

# stb_image reads the PNG files of the images the game keeps.
target_link_libraries(mm6r_assets PRIVATE stb::stb)

# cgltf reads the models of the art pack (model.cpp).
target_link_libraries(mm6r_assets PRIVATE cgltf::cgltf)

# nlohmann/json reads the art pack manifest and the resident head mesh.
target_link_libraries(mm6r_assets PRIVATE nlohmann_json::nlohmann_json)
