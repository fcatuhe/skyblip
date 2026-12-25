module Presentation::Markup
  FORBIDDEN_TAGS = %w[script iframe frame frameset object embed applet base meta link form input button textarea select option].freeze
  HREF_ATTRIBUTES = %w[href xlink:href].freeze
  SRC_ATTRIBUTES = %w[src poster data].freeze
  SAFE_HREF = /\A(?:https?:|mailto:|#|\/(?![\/\\])|(?![a-z][a-z0-9+.-]*:))/i
  SAFE_SRC = /\A(?:https?:|\/(?![\/\\])|data:image\/(?:png|jpe?g|gif|webp|avif);base64,[a-z0-9+\/=\s]+\z|(?![a-z][a-z0-9+.-]*:))/i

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
      cleaned = css.to_s.gsub("<", "\\3c ")
      loop do
        break unless cleaned.gsub!(/@import\b[^;]*;?/i, "")
      end
      cleaned
    end

    private
      def slide_element?(node)
        node.name == "section" || node["class"].to_s.split.include?("slide")
      end

      def sanitize_node(node)
        node.children.to_a.each do |child|
          next unless child.element?

          name = child.name.downcase
          if FORBIDDEN_TAGS.include?(name)
            child.remove
          elsif name == "style"
            child.content = sanitize_css(child.text)
            strip_unsafe_attributes(child)
          else
            strip_unsafe_attributes(child)
            sanitize_node(child)
          end
        end
      end

      def strip_unsafe_attributes(element)
        element.attribute_nodes.to_a.each do |attribute|
          name = attribute.name.downcase
          if unsafe_attribute?(name, attribute.value)
            attribute.remove
          end
        end
      end

      def unsafe_attribute?(name, value)
        return true if name.start_with?("on") || name == "srcdoc" || name == "formaction"

        cleaned = value.to_s.gsub(/[\x00-\x20]+/, "")
        if HREF_ATTRIBUTES.include?(name)
          !SAFE_HREF.match?(cleaned)
        elsif SRC_ATTRIBUTES.include?(name)
          !SAFE_SRC.match?(cleaned)
        else
          false
        end
      end
  end
end
