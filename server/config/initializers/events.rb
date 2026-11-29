module EventLog
  def self.emit(event) = Event.emit(event)

  def self.report(error, **) = Event.report(error, **)
end

Rails.event.subscribe EventLog
Rails.error.subscribe EventLog
