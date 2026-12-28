require "fileutils"
require "json"
require "net/http"
require "nokogiri"
require "open3"
require "resolv"

class Content::IndexNow
  include ActiveModel::Model
  include ActiveModel::Attributes

  ENDPOINT = URI("https://api.indexnow.org/indexnow").freeze
  BATCH_SIZE = 10_000
  KEY_FORMAT = /\A[a-zA-Z0-9-]{8,128}\z/
  COMMIT_FORMAT = /\A\h{40}\z/
  NETWORK_ERRORS = [
    Errno::ECONNREFUSED, Errno::ECONNRESET, Errno::EHOSTUNREACH, Errno::ENETUNREACH,
    Net::HTTPBadResponse, Net::OpenTimeout, Net::ProtocolError, Net::ReadTimeout,
    Net::WriteTimeout, OpenSSL::SSL::SSLError, Resolv::ResolvError, SocketError
  ].freeze

  SubmissionError = Class.new(StandardError)

  attribute :base_url, :string, default: -> { Rails.application.config.x.public_url }
  attribute :key, :string, default: -> { Rails.application.config.x.indexnow_key }
  attribute :build_dir, :string, default: -> { Rails.public_path.to_s }

  validates :base_url, presence: true, format: { with: /\Ahttps?:\/\/[^\s\/]+(?:\/[^\s]*)?\z/ }
  validates :key, presence: true, format: { with: KEY_FORMAT }
  validates :build_dir, presence: true

  def key_location
    Content.canonical_url("/#{key}.txt", host: base_url)
  end

  def key_file_path
    Pathname.new(build_dir).join("#{key}.txt")
  end

  def key_file_current?
    valid? && key_file_path.file? && key_file_path.read == key
  end

  def generate_key_file
    raise ActiveModel::ValidationError, self unless valid?

    FileUtils.mkdir_p(build_dir)
    key_file_path.write(key)
    key_file_path
  end

  def changed_urls(previous_xml:, current_xml:)
    current = sitemap_entries(current_xml)
    if previous_xml.blank?
      current.keys.sort
    else
      previous = sitemap_entries(previous_xml)
      added_or_updated = current.select { |loc, lastmod| previous[loc] != lastmod }.keys
      removed = previous.keys - current.keys
      (added_or_updated + removed).sort
    end
  end

  def urls_for_deploy(previous_ref: nil, repository: Rails.root.parent)
    current_xml = Pathname.new(build_dir).join("sitemap.xml").read
    if previous_ref.present? && COMMIT_FORMAT.match?(previous_ref)
      previous_key = git_show(repository, previous_ref, "server/public/#{key}.txt")
      previous_xml = git_show(repository, previous_ref, "server/public/sitemap.xml") if previous_key == key
      changed_urls(previous_xml:, current_xml:)
    else
      changed_urls(previous_xml: nil, current_xml:)
    end
  end

  def submit(urls)
    raise ActiveModel::ValidationError, self unless valid?

    accepted = normalize_urls(urls)
    return 0 if accepted.empty?

    accepted.each_slice(BATCH_SIZE) do |batch|
      post_batch(batch)
    end
    accepted.size
  end

  private
    def host
      URI.parse(base_url).host
    end

    def sitemap_entries(xml)
      Nokogiri::XML(xml).xpath("//xmlns:url").each_with_object({}) do |node, map|
        loc = node.at_xpath("xmlns:loc")&.text
        lastmod = node.at_xpath("xmlns:lastmod")&.text
        map[loc] = lastmod if loc.present?
      end
    end

    def normalize_urls(urls)
      Array(urls).filter_map do |raw|
        url = raw.to_s.strip
        next if url.empty?

        parsed = URI.parse(url)
        url if parsed.is_a?(URI::HTTP) && parsed.host == host
      rescue URI::InvalidURIError
        nil
      end.uniq
    end

    def post_batch(batch)
      payload = JSON.generate(host:, key:, keyLocation: key_location, urlList: batch)
      response = Net::HTTP.start(ENDPOINT.host, ENDPOINT.port, use_ssl: true, open_timeout: 5, read_timeout: 15, write_timeout: 5) do |http|
        request = Net::HTTP::Post.new(ENDPOINT)
        request["Content-Type"] = "application/json; charset=utf-8"
        request.body = payload
        http.request(request)
      end

      unless response.is_a?(Net::HTTPSuccess)
        raise SubmissionError, "IndexNow rejected submission with HTTP #{response.code}: #{response.body}"
      end
    rescue *NETWORK_ERRORS => error
      raise SubmissionError, "IndexNow request failed: #{error.class}: #{error.message}"
    end

    def git_show(repository, ref, relative_path)
      output, status = Open3.capture2("git", "-C", repository.to_s, "show", "#{ref}:#{relative_path}", err: File::NULL)
      output if status.success?
    end
end
