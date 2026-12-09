class OAuth::Client::Document
  MAX_URL_LENGTH = 1024
  PRIVATE_JWK_MEMBERS = %w[d p q dp dq qi oth k].freeze
  UNSAFE_URL_CHARS = /[\\\s\x00-\x1f\x7f]/

  attr_reader :name, :client_uri, :redirect_uris, :expires_at

  class << self
    def allowed(document_url)
      if valid_url?(document_url)
        document_url
      else
        raise refused("skyBlip does not take #{document_url.to_s.truncate(200).inspect} as a client_id")
      end
    end

    def fetch(document_url)
      response = OAuth::Remote.fetch(URI.parse(document_url))
      new(document_url, response.json, expires_at: response.expires_at)
    rescue OAuth::Remote::Unreadable => error
      raise refused(error.message)
    end

    def valid_url?(document_url)
      return false unless document_url.is_a?(String) && document_url.present? && document_url.length <= MAX_URL_LENGTH
      return false if document_url.match?(UNSAFE_URL_CHARS) || !document_url.start_with?("https://") || document_url.include?("#")

      authority = document_url.delete_prefix("https://").split(/[\/?]/, 2).first
      return false if authority.blank? || authority.include?("@")

      uri = URI.parse(document_url)
      return false unless uri.is_a?(URI::HTTPS) && uri.hostname.present? && !uri.hostname.end_with?(".")
      return false if OAuth::Client.own_host?(uri.hostname)

      raw_path = document_url.sub(/\Ahttps:\/\/[^\/?]*/, "").split("?", 2).first
      return false if raw_path.blank?

      raw_path.split("/").none? { it.gsub(/%2e/i, ".").in?(%w[. ..]) }
    rescue URI::InvalidURIError
      false
    end

    def refused(description) = OAuth::Error.new("invalid_client", description)
  end

  def initialize(document_url, metadata, expires_at: nil)
    @document_url = document_url
    @expires_at = expires_at

    if !metadata.is_a?(Hash)
      raise refused("is not a JSON object")
    elsif metadata["client_id"] != document_url
      raise refused("names another client_id")
    elsif holds_secret?(metadata)
      raise refused("holds secret material")
    elsif !public_client?(metadata)
      raise refused("is not a public client, its token_endpoint_auth_method is not none")
    elsif metadata["client_name"].blank? || !metadata["client_name"].is_a?(String)
      raise refused("has no client_name")
    else
      @name = metadata["client_name"].truncate(80)
      @client_uri = valid_client_uri(metadata["client_uri"])
      @redirect_uris = usable(metadata["redirect_uris"])
    end
  end

  private
    def holds_secret?(metadata)
      metadata.key?("client_secret") || metadata.key?("client_secret_expires_at") ||
        (metadata["jwks"].is_a?(Hash) && Array(metadata["jwks"]["keys"]).any? { it.is_a?(Hash) && (it.keys & PRIVATE_JWK_MEMBERS).any? })
    end

    def public_client?(metadata)
      methods = metadata["token_endpoint_auth_methods_supported"]
      if methods.is_a?(Array)
        methods.include?(OAuth::Client::AUTH_METHOD)
      else
        metadata["token_endpoint_auth_method"] == OAuth::Client::AUTH_METHOD
      end
    end

    def valid_client_uri(candidate)
      return nil if candidate.blank? || !candidate.is_a?(String)

      uri = URI.parse(candidate)
      candidate if uri.is_a?(URI::HTTPS) && uri.hostname.present?
    rescue URI::InvalidURIError
      nil
    end

    def usable(redirect_uris)
      usable = Array(redirect_uris).grep(String).select { |uri| acceptable?(uri) }

      if usable.any?
        usable
      else
        raise refused("lists no redirect_uri skyBlip sends codes to, a loopback or an https callback")
      end
    end

    def acceptable?(redirect_uri)
      return false if redirect_uri.length > MAX_URL_LENGTH || redirect_uri.match?(UNSAFE_URL_CHARS)

      uri = URI.parse(redirect_uri)
      uri.userinfo.nil? && uri.fragment.nil? &&
        (OAuth::Client.loopback?(uri) || OAuth::Client.https_redirect?(uri))
    rescue URI::InvalidURIError
      false
    end

    def refused(description) = self.class.refused("The client metadata document at #{@document_url} #{description}")
end
