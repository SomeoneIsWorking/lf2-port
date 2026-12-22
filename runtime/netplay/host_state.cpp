#include "host_state.h"

#include "dshow.h"
#include "dsound.h"
#include "gdi.h"
#include "guest_heap.h"
#include "hostwin.h"
#include "jit_executor.h"
#include "session_inputs.h"
#include "surface_memory.h"

#include <array>
#include <cstddef>

namespace lf2::netplay {
namespace {

struct Section {
    std::size_t (*size)();
    void (*save)(void *);
    void (*load)(const void *);
};

constexpr std::array<Section, 6> kSections{{
    {gdi_state_size, gdi_state_save, gdi_state_load},
    {hostwin_messages_size, hostwin_messages_save, hostwin_messages_load},
    {dshow_state_size, dshow_state_save, dshow_state_load},
    {input_state_size, input_state_save, input_state_load},
    {coop_state_size, coop_state_save, coop_state_load},
    {wide_state_size, wide_state_save, wide_state_load},
}};

std::vector<std::uint8_t> save_sections()
{
    std::size_t total = 0;
    for (const Section &section : kSections) {
        total += section.size();
    }
    std::vector<std::uint8_t> out(total);
    std::size_t at = 0;
    for (const Section &section : kSections) {
        section.save(out.data() + at);
        at += section.size();
    }
    return out;
}

void load_sections(const std::vector<std::uint8_t> &in)
{
    std::size_t at = 0;
    for (const Section &section : kSections) {
        section.load(in.data() + at);
        at += section.size();
    }
}

} // namespace

HostState HostState::capture()
{
    HostState host;
    lf2_jit_save_cpu(&host.cpu);
    host.random = *crt_random_guest();
    host.clock = guest_clock_state();
    host.loop = main_loop_state();
    host.heap_next = guest_heap_next();
    host.com = com_state();
    host.vram_next = ::vram_next();
    host.pcm_next = ::pcm_next();
    host.sections = save_sections();
    return host;
}

void HostState::restore() const
{
    com_restore(com);
    vram_restore(vram_next);
    pcm_restore(pcm_next);
    guest_heap_restore(heap_next);
    lf2_jit_load_cpu(&cpu);
    *crt_random_guest() = random;
    guest_clock_restore(clock);
    main_loop_restore(loop);
    load_sections(sections);
}

} // namespace lf2::netplay
