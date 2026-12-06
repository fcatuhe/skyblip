module SkypostHelper
  WAVE_OPACITY_NEAR = 0.65
  WAVE_OPACITY_FAR = 0.3

  def skypost_wave_opacity(index, count)
    if count > 1
      (WAVE_OPACITY_NEAR - (WAVE_OPACITY_NEAR - WAVE_OPACITY_FAR) * index / (count - 1)).round(2)
    else
      WAVE_OPACITY_NEAR
    end
  end
end
