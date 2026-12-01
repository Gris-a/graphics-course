#include "TextureMipmaps.hpp"

#include <etna/Etna.hpp>
#include <etna/GlobalContext.hpp>

#include <algorithm>
#include <array>
#include <stdexcept>

void generate_mipmaps(etna::Image& image, etna::OneShotCmdMgr& command_manager)
{
  const auto features =
    etna::get_context().getPhysicalDevice().getFormatProperties(image.getFormat());
  const auto required = vk::FormatFeatureFlagBits::eBlitSrc | vk::FormatFeatureFlagBits::eBlitDst |
    vk::FormatFeatureFlagBits::eSampledImageFilterLinear;
  if ((features.optimalTilingFeatures & required) != required)
    throw std::runtime_error("Texture format does not support linear mipmap generation");

  const auto extent = image.getExtent();
  ETNA_VERIFY(extent.depth == 1 && image.getLayerCount() == 1);
  auto commandBuffer = command_manager.start();
  ETNA_CHECK_VK_RESULT(commandBuffer.begin(vk::CommandBufferBeginInfo{}));
  etna::set_state(
    commandBuffer,
    image.get(),
    vk::PipelineStageFlagBits2::eTransfer,
    vk::AccessFlagBits2::eTransferWrite,
    vk::ImageLayout::eTransferDstOptimal,
    vk::ImageAspectFlagBits::eColor);
  etna::flush_barriers(commandBuffer);

  vk::Offset3D sourceSize{
    static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1};
  for (uint32_t level = 1; level < image.getMipLevelCount(); ++level)
  {
    vk::ImageMemoryBarrier2 barrier{
      .srcStageMask = vk::PipelineStageFlagBits2::eTransfer,
      .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
      .dstStageMask = vk::PipelineStageFlagBits2::eTransfer,
      .dstAccessMask = vk::AccessFlagBits2::eTransferRead,
      .oldLayout = vk::ImageLayout::eTransferDstOptimal,
      .newLayout = vk::ImageLayout::eTransferSrcOptimal,
      .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
      .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
      .image = image.get(),
      .subresourceRange = {vk::ImageAspectFlagBits::eColor, level - 1, 1, 0, 1}};
    commandBuffer.pipelineBarrier2(
      vk::DependencyInfo{.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
    const vk::Offset3D destinationSize{
      std::max(1, sourceSize.x / 2), std::max(1, sourceSize.y / 2), 1};
    const vk::ImageBlit region{
      .srcSubresource = {vk::ImageAspectFlagBits::eColor, level - 1, 0, 1},
      .srcOffsets = std::array<vk::Offset3D, 2>{vk::Offset3D{}, sourceSize},
      .dstSubresource = {vk::ImageAspectFlagBits::eColor, level, 0, 1},
      .dstOffsets = std::array<vk::Offset3D, 2>{vk::Offset3D{}, destinationSize}};
    commandBuffer.blitImage(
      image.get(),
      vk::ImageLayout::eTransferSrcOptimal,
      image.get(),
      vk::ImageLayout::eTransferDstOptimal,
      {region},
      vk::Filter::eLinear);
    barrier.srcAccessMask = vk::AccessFlagBits2::eTransferRead;
    barrier.dstAccessMask = vk::AccessFlagBits2::eTransferWrite;
    barrier.oldLayout = vk::ImageLayout::eTransferSrcOptimal;
    barrier.newLayout = vk::ImageLayout::eTransferDstOptimal;
    commandBuffer.pipelineBarrier2(
      vk::DependencyInfo{.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
    sourceSize = destinationSize;
  }
  ETNA_VERIFY(sourceSize.x == 1 && sourceSize.y == 1);
  etna::set_state(
    commandBuffer,
    image.get(),
    vk::PipelineStageFlagBits2::eFragmentShader,
    vk::AccessFlagBits2::eShaderSampledRead,
    vk::ImageLayout::eShaderReadOnlyOptimal,
    vk::ImageAspectFlagBits::eColor);
  etna::flush_barriers(commandBuffer);
  ETNA_CHECK_VK_RESULT(commandBuffer.end());
  command_manager.submitAndWait(std::move(commandBuffer));
}
