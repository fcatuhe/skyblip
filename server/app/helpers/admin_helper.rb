module AdminHelper
  STATUS_TONES = %i[ok warn alert muted].freeze

  def admin_status(label, tone)
    if STATUS_TONES.include?(tone)
      tag.span(label, class: "admin-status admin-status--#{tone}")
    else
      raise ArgumentError, "No admin status tone #{tone.inspect}, only #{STATUS_TONES.to_sentence}"
    end
  end
end
