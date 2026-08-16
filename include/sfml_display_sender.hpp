#pragma once

#include "types_sfml.hpp"

#include <print>
#include <stdexcept>
#include <stdexec/execution.hpp>

namespace ex = stdexec;

namespace render {

static auto MakeSfmlDisplaySender(SfmlState &st) {
    static AvrTimeCounter time_counter;
    return ex::then([&](FrameBuffer *fb) {
        if (fb == nullptr) {
            throw std::invalid_argument{"framebuffer must not be null"};
        }

        time_counter.Start();
        st.texture.update(fb->rgba.data());

        st.window.clear();
        st.window.draw(st.sprite);
        st.window.display();
        time_counter.End();

        if (time_counter.Count() % 10 == 0) {
            std::println("Average display time: {} ms over {} frames", time_counter.GetAvr(), time_counter.Count());
        }
    });
}
}  // namespace render
