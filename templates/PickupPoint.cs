using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class PickupPoint : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(100)]
        public string FriendlyName { get; set; }
        [MaxLength(100)]
        public string SystemName { get; set; }
        [MaxLength(350)]
        public string ImageUrl { get; set; }
        [MaxLength(50)]
        public string GhanaPostGps { get; set; }
        [MaxLength(100)]
        public string GpsCoordinates { get; set; }
        public bool IsActive { get; set; }
        public int TenantId { get; set; }
    }
}
