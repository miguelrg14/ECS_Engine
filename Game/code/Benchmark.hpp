// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <Engine.hpp>
#include <cstddef>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

/// Measures how the engine scales: fills the view with more and more spinning cubes and
/// writes the average time of every system to benchmark.csv. Run Genesis_Engine.exe --benchmark.
class Benchmark final : public engine::Task
{
    engine::Application & application;

    std::shared_ptr< engine::Mesh     > mesh;
    std::shared_ptr< engine::Material > material;

    std::size_t stage  = 0;
    std::size_t cubes  = 0;
    int         frame  = 0;
    double      total  = 0.0;

    std::map< std::string, double > task_totals;
    std::ofstream                   file;

public:

    explicit Benchmark (engine::Application & application);

    void initialize ()                 override;
    void execute    (float delta_time) override;

private:

    void grow_to (std::size_t count);
    void report  ();
};
