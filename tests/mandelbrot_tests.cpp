#include <gtest/gtest.h>

#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>

#include <exception>
#include <tuple>
#include <utility>

#include "mandelbrot_fractal_utils.hpp"
#include "mandelbrot_sender.hpp"
#include "sfml_events_handler.hpp"
#include "types_sfml.hpp"

namespace ex = stdexec;

namespace {

struct RecordingReceiver {
    using receiver_concept = ex::receiver_tag;

    enum class Result { none, value, error, stopped };

    Result *result;
    FrameBuffer **framebuffer{nullptr};

    void set_value() noexcept { *result = Result::value; }

    void set_value(FrameBuffer *fb) noexcept {
        if (framebuffer != nullptr) {
            *framebuffer = fb;
        }
        *result = Result::value;
    }

    void set_error(std::exception_ptr) noexcept { *result = Result::error; }
    void set_stopped() noexcept { *result = Result::stopped; }

    [[nodiscard]] auto get_env() const noexcept -> ex::env<> { return {}; }
};

TEST(MandelbrotUtils, ZeroBelongsToSetWithinIterationLimit) {
    constexpr std::uint32_t max_iterations = 100;
    EXPECT_EQ(mandelbrot::CalculateIterationsForPoint({0.0, 0.0}, max_iterations, 2.0), max_iterations);
}

TEST(MandelbrotUtils, EscapingPointStopsEarly) {
    constexpr std::uint32_t max_iterations = 100;
    const auto iterations = mandelbrot::CalculateIterationsForPoint({2.0, 0.0}, max_iterations, 2.0);
    EXPECT_LT(iterations, max_iterations);
}

TEST(MandelbrotUtils, PixelCoordinatesMapToViewport) {
    constexpr ViewPort viewport{-2.0, 2.0, -1.0, 1.0};

    const auto top_left = mandelbrot::Pixel2DToComplex(0, 0, viewport, 800, 400);
    const auto center = mandelbrot::Pixel2DToComplex(400, 200, viewport, 800, 400);

    EXPECT_DOUBLE_EQ(top_left.real(), -2.0);
    EXPECT_DOUBLE_EQ(top_left.imag(), -1.0);
    EXPECT_DOUBLE_EQ(center.real(), 0.0);
    EXPECT_DOUBLE_EQ(center.imag(), 0.0);
}

TEST(MandelbrotUtils, MaximumIterationsAreBlack) {
    constexpr std::uint32_t max_iterations = 100;
    const auto color = mandelbrot::IterationsToColor(max_iterations, max_iterations);

    EXPECT_EQ(color.r, 0);
    EXPECT_EQ(color.g, 0);
    EXPECT_EQ(color.b, 0);
}

TEST(MakeComputeSender, FillsFramebufferAndReturnsSamePointer) {
    constexpr RenderSettings settings{.width = 1, .height = 1, .max_iterations = 50, .escape_radius = 2.0};
    constexpr ViewPort viewport{0.0, 1.0, 0.0, 1.0};
    auto fb = FrameBuffer::Make(settings.width, settings.height);

    auto result = ex::sync_wait(ex::just(&fb) | mandelbrot::MakeComputeSender(settings, viewport));

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(std::get<0>(*result), &fb);
    EXPECT_EQ(fb.rgba[0], 0);
    EXPECT_EQ(fb.rgba[1], 0);
    EXPECT_EQ(fb.rgba[2], 0);
    EXPECT_EQ(fb.rgba[3], 255);
}

TEST(MakeComputeSender, WorksWithCustomReceiver) {
    constexpr RenderSettings settings{.width = 1, .height = 1, .max_iterations = 20, .escape_radius = 2.0};
    constexpr ViewPort viewport{2.0, 3.0, 0.0, 1.0};
    auto fb = FrameBuffer::Make(settings.width, settings.height);

    RecordingReceiver::Result result = RecordingReceiver::Result::none;
    FrameBuffer *returned_fb = nullptr;
    auto sender = ex::just(&fb) | mandelbrot::MakeComputeSender(settings, viewport);
    auto operation = ex::connect(std::move(sender), RecordingReceiver{&result, &returned_fb});

    ex::start(operation);

    EXPECT_EQ(result, RecordingReceiver::Result::value);
    EXPECT_EQ(returned_fb, &fb);
    EXPECT_EQ(fb.rgba[3], 255);
}

TEST(MakeComputeSender, ReportsErrorForNullFramebuffer) {
    constexpr RenderSettings settings{.width = 1, .height = 1, .max_iterations = 20, .escape_radius = 2.0};
    constexpr ViewPort viewport = AppState::INITIAL_VIEWPORT;
    RecordingReceiver::Result result = RecordingReceiver::Result::none;

    auto sender = ex::just(static_cast<FrameBuffer *>(nullptr)) | mandelbrot::MakeComputeSender(settings, viewport);
    auto operation = ex::connect(std::move(sender), RecordingReceiver{&result});

    ex::start(operation);

    EXPECT_EQ(result, RecordingReceiver::Result::error);
}

TEST(SfmlEventHandler, CompletesWithValueWhenWindowHasNoEvents) {
    sf::RenderWindow window;
    RenderSettings settings{.width = 800, .height = 600};
    AppState state;
    RecordingReceiver::Result result = RecordingReceiver::Result::none;

    auto operation = ex::connect(SfmlEventHandler{window, settings, state}, RecordingReceiver{&result});
    ex::start(operation);

    EXPECT_EQ(result, RecordingReceiver::Result::value);
}

TEST(SfmlEventHandler, CompletesStoppedWhenApplicationShouldExit) {
    sf::RenderWindow window;
    RenderSettings settings{.width = 800, .height = 600};
    AppState state;
    state.should_exit = true;
    RecordingReceiver::Result result = RecordingReceiver::Result::none;

    auto operation = ex::connect(SfmlEventHandler{window, settings, state}, RecordingReceiver{&result});
    ex::start(operation);

    EXPECT_EQ(result, RecordingReceiver::Result::stopped);
}

TEST(Integration, EventHandlerCanLeadIntoComputeSender) {
    constexpr RenderSettings settings{.width = 2, .height = 2, .max_iterations = 20, .escape_radius = 2.0};
    sf::RenderWindow window;
    AppState state;
    auto fb = FrameBuffer::Make(settings.width, settings.height);

    auto pipeline = SfmlEventHandler{window, settings, state} | ex::let_value([&]() {
                        return ex::just(&fb) | mandelbrot::MakeComputeSender(settings, state.viewport);
                    });

    const auto result = ex::sync_wait(std::move(pipeline));

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(std::get<0>(*result), &fb);
    for (std::size_t i = 3; i < fb.rgba.size(); i += 4) {
        EXPECT_EQ(fb.rgba[i], 255);
    }
}

TEST(Integration, ComputeSenderRunsOnStaticThreadPool) {
    constexpr RenderSettings settings{.width = 4, .height = 3, .max_iterations = 30, .escape_radius = 2.0};
    constexpr ViewPort viewport = AppState::INITIAL_VIEWPORT;
    auto fb = FrameBuffer::Make(settings.width, settings.height);
    exec::static_thread_pool pool{2};

    bool continuation_called = false;
    auto pipeline = ex::starts_on(pool.get_scheduler(), ex::just(&fb)) |
                    mandelbrot::MakeComputeSender(settings, viewport) |
                    ex::then([&continuation_called](FrameBuffer *computed) {
                        continuation_called = true;
                        return computed;
                    });

    const auto result = ex::sync_wait(std::move(pipeline));

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(std::get<0>(*result), &fb);
    EXPECT_TRUE(continuation_called);
    EXPECT_EQ(fb.rgba.size(), static_cast<std::size_t>(settings.width) * settings.height * 4u);
    for (std::size_t i = 3; i < fb.rgba.size(); i += 4) {
        EXPECT_EQ(fb.rgba[i], 255);
    }
}

}  // namespace
