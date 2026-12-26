module BriefingHelper
  def briefing_words
    words = t("briefing")
    words.slice(:words, :aircraft, :notices, :set_notices, :capture, :capture_notices, :screen_test, :report, :activation_notices, :browsers, :browsers_notices,
      :setup, :setup_notices, :station_status, :arrivals, :tango, :pair_notices, :channel).merge(
        firmware: words[:firmware].slice(:station_track),
        skypost: { install: words[:skypost][:install].slice(:usb), station: words[:skypost][:station].slice(:notices) })
  end

  def site_root_path
    root_path(locale: (I18n.locale unless I18n.locale == I18n.default_locale))
  end

  def same_page_in_every_locale = I18n.available_locales.index_with { request.path }

  def device_name(slug)
    tag = slug.split("-").last
    "#{product_label(Briefing::Product.of_slug(slug))} #{tag.upcase}"
  end

  def product_label(product)
    product.ground? ? "#{product.name} #{product.variants.first.capitalize}" : product.name
  end

  def skypost_station_name(slug, variant: nil)
    tag = slug.to_s.delete_prefix("post-").upcase
    label = variant == "deck" ? "skyPost Deck" : "skyPost"
    "#{label} #{tag}"
  end

  def build_label(build)
    name = if build[:track] == "beta" && build[:build]
      t("briefing.words.running", version: build[:build], track: t("briefing.words.track.beta"))
    else
      build[:track] == "development" ? build[:name] : build[:tag]
    end
    build[:full] ? "#{name}, #{t("firmwares.full")}" : name
  end

  def build_version(build)
    build[:track] == "development" ? build[:version] : build_label(build)
  end

  def release_label(release)
    if release.beta? && release.build
      t("briefing.words.running", version: release.build, track: t("briefing.words.track.beta"))
    elsif release.development?
      release.name
    else
      release.tag
    end
  end

  def version_name(release)
    release.development? ? release.version : release_label(release)
  end

  def capture_profile_names(slug)
    names = t("briefing.capture.profile_names").except(:screen)
    slug.start_with?("bravo-") ? names : names.except(:mode_s)
  end

  def capture_hint(slug)
    slug.start_with?("bravo-") ? "#{t("briefing.capture.hint")} #{t("briefing.capture.hint_mode_s")}" : t("briefing.capture.hint")
  end

  def screen_test_questions(way)
    Capture::SCREEN_ANSWERS.slice("first", "trend").merge("score" => Capture::SCREEN_SCORES)
      .merge(Capture::SCREEN_ANSWERS.slice("numbers", "white", "reference")).map do |question, answers|
      [ question, question == "score" ? "scores[#{way}]" : "observations[#{way}][#{question}]", answers ]
    end
  end

  def screen_test_way_hint(way)
    key = "briefing.screen_test.ways.#{way}"
    t(key) if I18n.exists?(key)
  end

  def screen_test_question_options(question)
    if question == "reference"
      { hidden: true, disabled: true, data: { question:, screen_test_target: "reference" } }
    else
      { data: { question: } }
    end
  end

  def aircraft_address_hint(slug)
    t("settings.aircraft_address_hints.#{slug.split("-").first}")
  end

  def recovery_hint(slug)
    t("briefing.firmware.recovery_hints.#{slug.split("-").first}")
  end
end
