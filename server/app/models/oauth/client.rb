class OAuth::Client < ApplicationRecord
  AUTH_METHOD = "none"
  UNUSED_FOR = 48.hours
  LOOPBACK_HOSTS = %w[127.0.0.1 localhost ::1].freeze

  has_many :grants, dependent: :destroy

  scope :unused, -> { where.missing(:grants).where(updated_at: ...UNUSED_FOR.ago) }

  class << self
    def identified_by(document_url)
      client = find_or_initialize_by(document_url: OAuth::Client::Document.allowed(document_url))

      if client.fresh?
        client
      else
        client.read_its_document
      end
    end

    def loopback?(uri) = uri.scheme == "http" && uri.hostname.in?(LOOPBACK_HOSTS)

    def https_redirect?(uri) = uri.is_a?(URI::HTTPS) && uri.hostname.present? && !own_host?(uri.hostname)

    def own_host?(host)
      return false if host.blank?

      [ Rails.configuration.x.public_url, OAuth.issuer ].any? do |url|
        URI.parse(url).hostname&.casecmp?(host)
      end
    end
  end

  def fresh? = persisted? && (expires_at || fetched_at + OAuth::Remote::MAX_CACHE).future?

  def read_its_document
    document = OAuth::Client::Document.fetch(document_url)
    update! name: document.name, client_uri: document.client_uri, redirect_uris: document.redirect_uris,
            fetched_at: Time.current, expires_at: document.expires_at
    self
  end

  def redirects_to?(candidate)
    uri = parsed(candidate)

    uri.present? && redirect_uris.any? { |registered| same_redirect?(parsed(registered), uri) }
  end

  def redirect_host(candidate)
    uri = parsed(candidate)

    self.class.loopback?(uri) ? "this computer" : uri.hostname
  end

  private
    def parsed(uri)
      URI.parse(uri.to_s)
    rescue URI::InvalidURIError
      nil
    end

    def same_redirect?(registered, candidate)
      if self.class.loopback?(registered)
        self.class.loopback?(candidate) && candidate.userinfo.nil? && candidate.fragment.nil? &&
          [ registered.hostname, registered.path, registered.query ] == [ candidate.hostname, candidate.path, candidate.query ]
      else
        registered.to_s == candidate.to_s
      end
    end
end
