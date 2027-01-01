require_relative "gh"

class FirmwareChanges
  PATHS = %w[firmware/ scripts/build_image.sh scripts/mkuf2.py].freeze
  SKYBLIP_PATHS = %w[
    firmware/products/skyblip_go/
    firmware/products/skyblip_bravo/
    firmware/protocols/adsb/
    firmware/protocols/alptas/
    firmware/boards/lilygo/t_echo_plus/
    firmware/boards/seeed/meshtracker_x1/
    firmware/simulator/
    firmware/scenarios/
    scripts/mkuf2.py
  ].freeze
  SKYPOST_PATHS = %w[
    firmware/products/skypost/
    firmware/protocols/adsbfi/
    firmware/protocols/ogn_aprs/
    firmware/boards/lilygo/t_beam_supreme/
    firmware/boards/heltec/wifi_lora_32_v4/
  ].freeze
  GROUPS = %i[skyblip skypost].freeze
  HEADING = "## What's Changed".freeze
  PULL_REQUEST = %r{\A\* (?<title>.+) by @\S+ in https://github\.com/\S+/pull/(?<number>\d+)\z}

  def initialize(repository:, tag:, previous:, sha: nil)
    @repository = repository
    @tag = tag
    @previous = previous
    @sha = sha
  end

  def pull_requests
    @pull_requests ||= entries.map(&:first)
  end

  def titles = pull_requests.map { |line| line[PULL_REQUEST, :title] }

  def titles_by_group
    GROUPS.to_h do |group|
      [ group, entries.filter_map { |line, groups| line[PULL_REQUEST, :title] if groups.include?(group) } ]
    end
  end

  private
    attr_reader :repository, :tag, :previous, :sha

    def entries
      @entries ||= pull_request_lines(generated_notes).filter_map do |line|
        groups = groups_for(line[PULL_REQUEST, :number])
        [ line, groups ] if groups.any?
      end
    end

    def generated_notes
      fields = [ "tag_name=#{tag}", ("target_commitish=#{sha}" if sha), ("previous_tag_name=#{previous}" if previous) ].compact
      Gh.run("api", "repos/#{repository}/releases/generate-notes", *fields.flat_map { |field| [ "-f", field ] }, "--jq", ".body")
    end

    def pull_request_lines(generated)
      generated.lines(chomp: true).drop_while { |line| line != HEADING }.drop(1)
        .take_while { |line| line.empty? || line.start_with?("* ") }
        .grep(PULL_REQUEST)
    end

    def groups_for(number)
      files = Gh.run("api", "--paginate", "repos/#{repository}/pulls/#{number}/files", "--jq", ".[].filename").lines(chomp: true)
      firmware_files = files.select { |file| file.start_with?(*PATHS) }
      return [] if firmware_files.empty?

      firmware_files.each_with_object([]) do |file, groups|
        if file.start_with?(*SKYBLIP_PATHS)
          groups << :skyblip
        elsif file.start_with?(*SKYPOST_PATHS)
          groups << :skypost
        else
          groups.concat(GROUPS)
        end
      end.uniq
    end
end
