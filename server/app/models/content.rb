module Content
  OWN_HOSTS = begin
    host = URI(Rails.application.config.x.public_url).host.downcase
    [ host, "www.#{host.delete_prefix("www.")}" ].uniq.freeze
  end

  def self.canonical_url(path, host: Rails.application.config.x.public_url)
    "#{host.delete_suffix("/")}#{path}"
  end

  def self.outbound_url?(href)
    return false unless href.is_a?(String) && href.match?(%r{\A(?:https?:)?//}i)

    host = URI.parse(href).host&.downcase
    host.present? && OWN_HOSTS.exclude?(host)
  rescue URI::InvalidURIError
    false
  end
end
