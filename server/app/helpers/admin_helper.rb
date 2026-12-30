module AdminHelper
  STATUS_TONES = %i[ok warn alert muted].freeze

  def admin_status(label, tone)
    if STATUS_TONES.include?(tone)
      tag.span(label, class: "admin-status admin-status--#{tone}")
    else
      raise ArgumentError, "No admin status tone #{tone.inspect}, only #{STATUS_TONES.to_sentence}"
    end
  end

  def admin_time(time, seconds: false)
    format =
      if time.year != Time.current.year then "%b %-d, %Y"
      elsif seconds then "%b %-d, %H:%M:%S"
      else "%b %-d, %H:%M"
      end
    admin_time_tag(time, format)
  end

  def admin_seen(first, last)
    if first.to_date == last.to_date
      admin_day(first)
    else
      safe_join([ admin_day(first), admin_day(last) ], " to ")
    end
  end

  def admin_none(text = "none") = tag.span(text, class: "quiet")

  def admin_device_link(slug)
    if slug
      ids = admin_unit_ids_named(slug)
      if ids.one?
        link_to slug, admin_unit_path(ids.first), class: "mono"
      else
        tag.span(slug, class: "mono")
      end
    end
  end

  def admin_support_link(browser)
    link_to support_code(browser), admin_events_path(browser:), class: "mono" if browser.present?
  end

  def admin_form_errors(record)
    if record.errors.any?
      tag.ul(class: "admin-flash admin-flash--alert", role: "alert") do
        safe_join(record.errors.full_messages.map { tag.li(it) })
      end
    end
  end

  private
    def admin_day(time) = admin_time_tag(time, time.year == Time.current.year ? "%b %-d" : "%b %-d, %Y")

    def admin_time_tag(time, format)
      tag.time(l(time, format:), datetime: time.utc.iso8601, title: time.utc.strftime("%Y-%m-%d %H:%M:%S UTC"))
    end

    def admin_unit_ids_named(slug)
      (@admin_unit_ids_by_slug ||= {})[slug] ||= Unit.with_slug(slug).ids
    end
end
