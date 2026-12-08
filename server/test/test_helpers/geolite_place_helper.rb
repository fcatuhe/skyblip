require_relative "maxmind_database_file"

module GeolitePlaceHelper
  private
    def with_geolite_place(country_code)
      path = Pathname.new(Dir.mktmpdir).join("GeoLite2-City.mmdb")
      MaxmindDatabaseFile.write(path, build_epoch: 0, place: { "country" => { "iso_code" => country_code, "names" => { "en" => country_code } } })
      configured = Rails.configuration.x.geolite_city_database
      Rails.configuration.x.geolite_city_database = path
      Maxmind::GeoliteCityDatabase.instance_variable_set(:@reader, nil)
      yield
    ensure
      Rails.configuration.x.geolite_city_database = configured
      Maxmind::GeoliteCityDatabase.instance_variable_set(:@reader, nil)
      FileUtils.remove_entry(path.dirname)
    end
end
