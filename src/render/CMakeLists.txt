find_package(bgfx REQUIRED CONFIG)
find_package(imgui REQUIRED CONFIG)

include(shaders)

mm6r_add_module(render
    SOURCES
        camera.cpp
        canvas.cpp
        draw_series.cpp
        imgui_input.cpp
        imgui_layer.cpp
        indoor_scene.cpp
        portal_visibility.cpp
        map_view.cpp
        sprite_billboards.cpp
        fire_effects.cpp
        fire_shadows.cpp
        gpu_times.cpp
        frame_data.cpp
        graphics_api.cpp
        renderer.cpp
        room_casters.cpp
        room_contact.cpp
        room_light.cpp
        outdoor_background.cpp
        precipitation.cpp
        precipitation_pass.cpp
        sea_waves.cpp
        shader_blob.cpp
        shader_program.cpp
        shadow_cascades.cpp
        shadow_map.cpp
        texture.cpp
        world_pass.cpp
    DEPS
        mm6r::core
        mm6r::assets
        mm6r::platform
        bgfx::bgfx
        imgui::imgui
)
if(WIN32)
    # The names of the graphics cards for the log (graphics_api.cpp).
    target_link_libraries(mm6r_render PRIVATE dxgi)
endif()

foreach(group contact dome film fire fireshadow gem imgui lacquer outline plasma portrait precipitation shadow sky smoke tube world)
    set(shader_dir ${PROJECT_SOURCE_DIR}/shaders/${group})
    mm6r_add_shaders(mm6r_render
        GROUP ${group}
        VARYING ${shader_dir}/varying.def.sc
        SHADERS ${shader_dir}/vs_${group}.sc ${shader_dir}/fs_${group}.sc
    )
endforeach()

set(shader_dir ${PROJECT_SOURCE_DIR}/shaders/shadow)
mm6r_add_shaders(mm6r_render
    GROUP shadow_opaque
    VARIANT opaque
    VARYING ${shader_dir}/varying.def.sc
    SHADERS ${shader_dir}/fs_shadow.sc
)

set(shader_dir ${PROJECT_SOURCE_DIR}/shaders/finish)
mm6r_add_shaders(mm6r_render
    GROUP finish
    VARYING ${shader_dir}/varying.def.sc
    SHADERS ${shader_dir}/vs_finish.sc ${shader_dir}/fs_bloom.sc ${shader_dir}/fs_shafts.sc
        ${shader_dir}/fs_finish.sc
)

set(shader_dir ${PROJECT_SOURCE_DIR}/shaders/world)
# Keep the sky reflection and surface BRDF out of each other's GPU program.
# All three variants use the same varyings and lighting uniforms.
foreach(variant waves fountain)
    mm6r_add_shaders(mm6r_render
        GROUP ${variant}
        VARIANT ${variant}
        VARYING ${shader_dir}/varying.def.sc
        SHADERS ${shader_dir}/fs_world.sc
    )
endforeach()
mm6r_add_shaders(mm6r_render
    GROUP skin
    VARYING ${shader_dir}/varying.def.sc
    SHADERS ${shader_dir}/vs_skin.sc ${shader_dir}/vs_skin_depth.sc ${shader_dir}/vs_skin_fire.sc
)
mm6r_add_shaders(mm6r_render
    GROUP cover
    VARYING ${shader_dir}/varying.def.sc
    SHADERS ${shader_dir}/vs_cover_depth.sc
)
