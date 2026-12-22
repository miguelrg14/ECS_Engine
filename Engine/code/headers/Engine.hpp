// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// Single include for the Game project.

#pragma once

#include "components.hpp"
#include "core/Application.hpp"
#include "core/Input.hpp"
#include "core/Kernel.hpp"
#include "core/Log.hpp"
#include "core/Task.hpp"
#include "core/Timer.hpp"
#include "core/Window.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "ecs/View.hpp"
#include "events/Collision_Events.hpp"
#include "events/Event_Bus.hpp"
#include "renderer/Camera.hpp"
#include "renderer/Frustum.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Model_Loader.hpp"
#include "renderer/Render_Command.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Shader.hpp"
#include "renderer/Texture.hpp"
#include "resources/Resource_Manager.hpp"
#include "scripting/Script.hpp"
#include "scripting/Script_Component.hpp"
#include "systems/Collision_System.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Movement_System.hpp"
#include "systems/Physics_System.hpp"
#include "systems/Render_System.hpp"
#include "systems/Script_System.hpp"
#include "systems/Transform_System.hpp"
