module Presentation::Markup
  FORBIDDEN_TAGS = %w[
    script iframe frame frameset object embed applet base meta link form input button textarea select option
    animate animatemotion animatetransform set foreignobject template noscript xmp noembed noframes plaintext
    handler listener turbo-frame turbo-stream turbo-stream-source turbo-cable-stream-source
  ].freeze
  HREF_ATTRIBUTES = %w[href xlink:href].freeze
  SRC_ATTRIBUTES = %w[src poster data].freeze
  SAFE_HREF = /\A(?:https?:|mailto:|#|\/(?![\/\\])|(?![a-z][a-z0-9+.-]*:))/i
  SAFE_SRC = /\A(?:https?:|\/(?![\/\\])|data:image\/(?:png|jpe?g|gif|webp|avif);base64,[a-z0-9+\/=\s]+\z|(?![a-z][a-z0-9+.-]*:))/i
  STIMULUS_OR_TURBO = /\Adata-(?:controller|action|target|turbo(?:-[a-z0-9-]+)?|[a-z0-9-]+-(?:target|value|param|outlet|class))\z/
  SRCSET_DESCRIPTOR = /\A(?:\s+(?:\d+w|\d+(?:\.\d+)?x))?\s*\z/i
  CSS_AT_KEYWORD = /@(?:\/\*.*?\*\/)*((?:\\[0-9a-f]{1,6}(?:\r\n|[ \t\r\n\f])?|\\[^0-9a-f\r\n\f]|[a-z0-9_-])+)/im

  class << self
    def slides_count(html)
      Nokogiri::HTML5.fragment(html.to_s).element_children.count { slide_element?(it) }
    end

    def sanitize_html(html)
      fragment = Nokogiri::HTML5.fragment(html.to_s)
      sanitize_node(fragment)
      fragment.to_html
    end

    def sanitize_css(css)
      cleaned = css.to_s.gsub("<") { "\\3c " }
      loop do
        updated = remove_css_imports(cleaned)
        break if updated == cleaned

        cleaned = updated
      end
      cleaned
    end

    private
      def remove_css_imports(css)
        result = +""
        position = 0
        while (match = CSS_AT_KEYWORD.match(css, position))
          if css_at_keyword(match[1]) == "import"
            result << css[position...match.begin(0)]
            statement_end = css.index(/[;{}]/, match.end(0))
            position = if statement_end
              css[statement_end] == ";" ? statement_end + 1 : statement_end
            else
              css.length
            end
          else
            result << css[position...match.end(0)]
            position = match.end(0)
          end
        end
        result << css[position..]
      end
      def slide_element?(node)
        node.name == "section" || node["class"].to_s.split.include?("slide")
      end

      def sanitize_node(node)
        node.children.to_a.each do |child|
          next unless child.element?

          name = child.name.downcase
          if FORBIDDEN_TAGS.include?(name) || name.start_with?("turbo-")
            child.remove
          elsif name == "style"
            child.content = sanitize_css(child.text)
            strip_unsafe_attributes(child, name)
          else
            strip_unsafe_attributes(child, name)
            sanitize_node(child)
          end
        end
      end

      def strip_unsafe_attributes(element, element_name)
        element.attribute_nodes.to_a.each do |attribute|
          name = attribute.name.downcase
          if unsafe_attribute?(element_name, name, attribute.value)
            attribute.remove
          end
        end
      end

      def unsafe_attribute?(element_name, name, value)
        return true if name.start_with?("on") || name == "srcdoc" || name == "formaction" || STIMULUS_OR_TURBO.match?(name)

        if name == "srcset"
          !safe_srcset?(value)
        else
          cleaned = value.to_s.gsub(/[\x00-\x20]+/, "")
          if HREF_ATTRIBUTES.include?(name)
            element_name == "use" ? !cleaned.start_with?("#") : !SAFE_HREF.match?(cleaned)
          elsif SRC_ATTRIBUTES.include?(name)
            !SAFE_SRC.match?(cleaned)
          else
            false
          end
        end
      end

      def safe_srcset?(value)
        text = value.to_s.strip
        return false if text.empty?

        candidates = []
        index = 0
        while index < text.length
          index += 1 while index < text.length && text[index].match?(/[\s,]/)
          break if index >= text.length

          url_start = index
          if text[index..].match?(/\Adata:/i)
            index += 1 while index < text.length && !text[index].match?(/\s/)
          else
            index += 1 while index < text.length && !text[index].match?(/[\s,]/)
          end
          url = text[url_start...index]
          return false if url.empty?

          descriptor_start = index
          index += 1 while index < text.length && text[index] != ","
          return false unless SRCSET_DESCRIPTOR.match?(text[descriptor_start...index])

          candidates << url
        end

        candidates.any? && candidates.all? { SAFE_SRC.match?(it.gsub(/[\x00-\x20]+/, "")) }
      end

      def css_at_keyword(raw)
        raw
          .gsub(/\\([0-9a-f]{1,6})(?:\r\n|[ \t\r\n\f])?/i) do
            code = Regexp.last_match(1).to_i(16)
            if code.between?(1, 0x10FFFF) && !(0xD800..0xDFFF).cover?(code)
              code.chr(Encoding::UTF_8)
            else
              ""
            end
          end
          .gsub(/\\(.)/, '\1')
          .downcase
      end
  end
end
