class Release::Notes
  NEWS_HEADINGS = { en: "What's new", fr: "Nouveautés", de: "Neuigkeiten", it: "Novità", es: "Novedades", sv: "Nyheter", nl: "Nieuws", pl: "Nowości" }.freeze
  GROUP_HEADINGS = { skyblip: "skyBlip", skypost: "skyPost" }.freeze
  PRODUCT_HEADINGS = { "go" => "skyBlip Go", "bravo" => "skyBlip Bravo", "skypost" => "skyPost" }.freeze
  TECHNICAL_HEADING = "What's Changed".freeze
  PULL_REQUEST = %r{\A(?<title>.+) by @\S+ in (?<url>https://github\.com/#{Release::REPOSITORY}/pull/\d+)\z}
  Change = Data.define(:text, :url)

  def initialize(markdown)
    @sections = items_by_heading(markdown.gsub(/<!--.*?-->/m, ""))
  end

  def news(locale, group: nil)
    if group
      news_by_group(locale).fetch(group.to_sym, [])
    else
      news_by_group(locale).values.flatten
    end
  end

  def news_by_group(locale)
    heading = NEWS_HEADINGS[locale.to_sym]
    english = NEWS_HEADINGS.fetch(:en)
    GROUP_HEADINGS.keys.each_with_object({}) do |group, grouped|
      texts = group_items(heading, group).presence || group_items(english, group)
      grouped[group] = texts.map { |text| Change.new(text:, url: nil) } if texts.any?
    end
  end

  def technical
    section_items(TECHNICAL_HEADING).map do |text|
      if (pull_request = PULL_REQUEST.match(text))
        Change.new(text: pull_request[:title], url: pull_request[:url])
      else
        Change.new(text:, url: nil)
      end
    end
  end

  def usb_link?(product = nil)
    headings = product ? [ PRODUCT_HEADINGS.fetch(product) ] : @sections.keys.select { it.start_with?("skyBlip ") }
    headings.any? { |heading| section_items(heading).any? { it.include?("over Bluetooth or USB") } }
  end

  private
    def items_by_heading(markdown)
      heading = nil
      subheading = nil
      markdown.lines(chomp: true).each_with_object({}) do |line, sections|
        if (title = line[/\A##\s+(.+?)\s*\z/, 1])
          heading = title
          subheading = nil
        elsif heading && (subtitle = line[/\A###\s+(.+?)\s*\z/, 1])
          subheading = normalize_group(subtitle)
        elsif heading && (item = line[/\A[*-]\s+(.+?)\s*\z/, 1])
          ((sections[heading] ||= {})[subheading] ||= []) << item
        end
      end
    end

    def normalize_group(subtitle)
      GROUP_HEADINGS.key(subtitle) || GROUP_HEADINGS.find { |_key, label| label.casecmp?(subtitle) }&.first || subtitle
    end

    def group_items(heading, group)
      subsections = @sections.fetch(heading, {})
      if group == :skyblip
        subsections.fetch(nil, []) + subsections.fetch(:skyblip, [])
      else
        subsections.fetch(group, [])
      end
    end

    def section_items(heading)
      @sections.fetch(heading, {}).values.flatten
    end
end
