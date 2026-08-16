#pragma once

#include "mandelbrot_fractal_utils.hpp"
#include "types_sfml.hpp"

#include <print>
#include <stdexcept>
#include <stdexec/execution.hpp>

namespace ex = stdexec;

namespace mandelbrot {

static auto MakeComputeSender(RenderSettings settings, ViewPort viewport) {
    static AvrTimeCounter time_counter;

    return ex::then([settings, viewport](FrameBuffer *fb) {
               if (fb == nullptr) {
                   throw std::invalid_argument{"framebuffer must not be null"};
               }
               if (settings.width == 0 || settings.height == 0) {
                   throw std::invalid_argument{"render dimensions must be greater than zero"};
               }
               if (fb->width != settings.width || fb->height != settings.height) {
                   throw std::invalid_argument{"framebuffer dimensions do not match render settings"};
               }

               const auto required_size = static_cast<std::size_t>(fb->width) * fb->height * 4u;
               if (fb->rgba.size() < required_size) {
                   throw std::invalid_argument{"framebuffer storage is too small"};
               }

               time_counter.Start();

               for (std::uint32_t y = 0; y < fb->height; ++y) {
                   for (std::uint32_t x = 0; x < fb->width; ++x) {
                       const auto point = Pixel2DToComplex(x, y, viewport, settings.width, settings.height);
                       const auto iterations =
                           CalculateIterationsForPoint(point, settings.max_iterations, settings.escape_radius);
                       const auto color = IterationsToColor(iterations, settings.max_iterations);

                       const auto offset = (static_cast<std::size_t>(y) * fb->width + x) * 4u;
                       fb->rgba[offset] = color.r;
                       fb->rgba[offset + 1] = color.g;
                       fb->rgba[offset + 2] = color.b;
                       fb->rgba[offset + 3] = 255u;
                   }
               }

               return fb;
           }) |
           ex::then([](FrameBuffer *fb) {
               time_counter.End();
               if (time_counter.Count() % 10 == 0) {
                   std::println("\nAverage compute time: {} ms over {} frames", time_counter.GetAvr(),
                                time_counter.Count());
               }
               return fb;
           });
}

}  // namespace mandelbrot
