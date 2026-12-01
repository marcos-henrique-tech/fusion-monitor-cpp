/**
 * @file FrameMetricsBackendFactory.cpp
 * @author Marcos Henrique
 * @date 29/11/2026
 */
#include "common/frame/IFrameMetricsBackend.hpp"

#if defined(_WIN32) && defined(NY_HAS_PRESENTMON)
#  include "windows/frame/PresentMonFrameBackend.hpp"
#elif defined(__APPLE__)
#  include "mac/frame/MacFrameMetricsBackend.hpp"
#endif

namespace ny::infra::common::frame {

std::unique_ptr<IFrameMetricsBackend> createPlatformFrameMetricsBackend()
{
#if defined(_WIN32) && defined(NY_HAS_PRESENTMON)
    return std::make_unique<ny::infra::windows::frame::PresentMonFrameBackend>();
#elif defined(__APPLE__)
    return std::make_unique<ny::infra::mac::frame::MacFrameMetricsBackend>();
#else
    return nullptr;
#endif
}

} // namespace ny::infra::common::frame
